// Lattice benchmark harness (T6/T8): drives the search engines directly.
//
//   lattice_bench --dataset synthetic --n 100000 --dim 128 --index flat
//   lattice_bench --dataset fvecs --base data/sift/sift_base.fvecs \
//                 --query data/sift/sift_query.fvecs --metric l2 --index both
//
// Single-threaded. Ground truth is recomputed with FlatSearch on the first n
// base vectors. For cosine, vectors and queries are normalized here (that is
// what Collection does before handing them to an engine).

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include <lattice/distance/kernels.hpp>
#include <lattice/search/flat_search.hpp>

#if __has_include(<lattice/search/hnsw_search.hpp>)
#include <lattice/search/hnsw_search.hpp>
#include <lattice/search/index_config.hpp>
#define LATTICE_BENCH_HAS_HNSW 1
#else
#define LATTICE_BENCH_HAS_HNSW 0
#endif

#ifdef __APPLE__
#include <mach/mach.h>
#include <sys/sysctl.h>
#endif
#include <sys/utsname.h>
#include <unistd.h>

#ifndef LATTICE_BENCH_BUILD_TYPE
#define LATTICE_BENCH_BUILD_TYPE "unknown"
#endif
#ifndef LATTICE_BENCH_CXX_FLAGS
#define LATTICE_BENCH_CXX_FLAGS ""
#endif

using namespace lattice;
using Clock = std::chrono::steady_clock;

namespace {

// ------------------------------------------------------------------ config

struct Config {
    std::string dataset = "synthetic";
    std::string base_path, query_path;
    std::size_t n = 100000;
    std::size_t dim = 128;
    std::size_t nq = 1000;
    std::size_t k = 10;
    std::string metric = "cosine";
    std::string index = "flat";
    std::vector<std::size_t> M{16};
    std::size_t ef_construction = 200;
    std::vector<std::size_t> ef_search{10, 20, 50, 100, 200, 400};
    std::vector<int> heuristic{1};
    std::size_t runs = 3;
    std::uint64_t seed = 42;
    std::size_t clusters = 100;
    double sigma = 0.3;
    std::string csv, md, label;
};

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, sep)) {
        if (!item.empty()) out.push_back(item);
    }
    return out;
}

std::vector<std::size_t> parseSizeList(const std::string& s) {
    std::vector<std::size_t> out;
    for (const auto& t : split(s, ',')) out.push_back(static_cast<std::size_t>(std::stoull(t)));
    if (out.empty()) throw std::runtime_error("empty list: " + s);
    return out;
}

void usage() {
    std::fprintf(stderr,
        "usage: lattice_bench [--dataset synthetic|fvecs] [--base P --query P] [--n N] [--dim D]\n"
        "  [--nq Q] [--k K] [--metric cosine|l2] [--index flat|hnsw|both] [--M 8,16,32]\n"
        "  [--ef-construction N] [--ef-search 10,20,...] [--heuristic 0,1] [--runs R]\n"
        "  [--seed S] [--clusters C] [--sigma X] [--csv PATH] [--md PATH] [--label TEXT]\n");
}

bool parseArgs(int argc, char** argv, Config& c) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--help" || a == "-h") return false;
        if (i + 1 >= argc) {
            std::fprintf(stderr, "missing value for %s\n", a.c_str());
            return false;
        }
        const std::string v = argv[++i];
        if (a == "--dataset") c.dataset = v;
        else if (a == "--base") c.base_path = v;
        else if (a == "--query") c.query_path = v;
        else if (a == "--n") c.n = static_cast<std::size_t>(std::stoull(v));
        else if (a == "--dim") c.dim = static_cast<std::size_t>(std::stoull(v));
        else if (a == "--nq") c.nq = static_cast<std::size_t>(std::stoull(v));
        else if (a == "--k") c.k = static_cast<std::size_t>(std::stoull(v));
        else if (a == "--metric") c.metric = v;
        else if (a == "--index") c.index = v;
        else if (a == "--M") c.M = parseSizeList(v);
        else if (a == "--ef-construction") c.ef_construction = static_cast<std::size_t>(std::stoull(v));
        else if (a == "--ef-search") c.ef_search = parseSizeList(v);
        else if (a == "--heuristic") {
            c.heuristic.clear();
            for (auto s : parseSizeList(v)) c.heuristic.push_back(s != 0 ? 1 : 0);
        }
        else if (a == "--runs") c.runs = static_cast<std::size_t>(std::stoull(v));
        else if (a == "--seed") c.seed = std::stoull(v);
        else if (a == "--clusters") c.clusters = static_cast<std::size_t>(std::stoull(v));
        else if (a == "--sigma") c.sigma = std::stod(v);
        else if (a == "--csv") c.csv = v;
        else if (a == "--md") c.md = v;
        else if (a == "--label") c.label = v;
        else {
            std::fprintf(stderr, "unknown flag %s\n", a.c_str());
            return false;
        }
    }
    if (c.dataset != "synthetic" && c.dataset != "fvecs") return false;
    if (c.metric != "cosine" && c.metric != "l2") return false;
    if (c.index != "flat" && c.index != "hnsw" && c.index != "both") return false;
    if (c.dataset == "fvecs" && (c.base_path.empty() || c.query_path.empty())) {
        std::fprintf(stderr, "--dataset fvecs needs --base and --query\n");
        return false;
    }
    if (c.runs == 0 || c.k == 0 || c.n == 0 || c.nq == 0) return false;
    return true;
}

// ------------------------------------------------------------------- data

struct Data {
    std::size_t dim = 0;
    std::size_t n = 0;
    std::size_t nq = 0;
    std::vector<float> base;     // n * dim
    std::vector<float> queries;  // nq * dim
};

// Reads up to `max_rows` rows of an .fvecs file (int32 dim + dim floats per row).
std::vector<float> readFvecs(const std::string& path, std::size_t max_rows, std::size_t& dim_out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::vector<float> out;
    std::size_t dim = 0;
    std::size_t rows = 0;
    while (rows < max_rows) {
        std::int32_t d = 0;
        if (!in.read(reinterpret_cast<char*>(&d), sizeof(d))) break;
        if (d <= 0) throw std::runtime_error("bad dimension in " + path);
        if (dim == 0) {
            dim = static_cast<std::size_t>(d);
            out.reserve(std::min<std::size_t>(max_rows, 2000000) * dim);
        } else if (static_cast<std::size_t>(d) != dim) {
            throw std::runtime_error("inconsistent dimension in " + path);
        }
        const std::size_t old = out.size();
        out.resize(old + dim);
        if (!in.read(reinterpret_cast<char*>(out.data() + old),
                     static_cast<std::streamsize>(dim * sizeof(float)))) {
            out.resize(old);
            break;
        }
        ++rows;
    }
    dim_out = dim;
    return out;
}

Data loadFvecs(const Config& c) {
    Data d;
    std::size_t qdim = 0;
    d.base = readFvecs(c.base_path, c.n, d.dim);
    d.queries = readFvecs(c.query_path, c.nq, qdim);
    if (d.dim == 0 || d.base.empty()) throw std::runtime_error("empty base file");
    if (qdim != d.dim) throw std::runtime_error("base/query dimension mismatch");
    d.n = d.base.size() / d.dim;
    d.nq = d.queries.size() / d.dim;
    return d;
}

Data makeSynthetic(const Config& c) {
    Data d;
    d.dim = c.dim;
    d.n = c.n;
    d.nq = c.nq;
    // Three independent RNG streams so queries never depend on n and are
    // never members of the base set.
    std::mt19937_64 rng_centres(c.seed);
    std::mt19937_64 rng_base(c.seed * 2654435761ULL + 1);
    std::mt19937_64 rng_query(c.seed * 2654435761ULL + 2);
    std::uniform_real_distribution<float> uni(-1.0F, 1.0F);
    std::normal_distribution<float> gauss(0.0F, static_cast<float>(c.sigma));
    const std::size_t nc = std::max<std::size_t>(1, c.clusters);
    std::vector<float> centres(nc * d.dim);
    for (auto& x : centres) x = uni(rng_centres);

    auto fill = [&](std::vector<float>& out, std::size_t count, std::mt19937_64& rng) {
        out.resize(count * d.dim);
        std::uniform_int_distribution<std::size_t> pick(0, nc - 1);
        for (std::size_t i = 0; i < count; ++i) {
            const float* ctr = &centres[pick(rng) * d.dim];
            for (std::size_t j = 0; j < d.dim; ++j) out[i * d.dim + j] = ctr[j] + gauss(rng);
        }
    };
    fill(d.base, d.n, rng_base);
    fill(d.queries, d.nq, rng_query);
    return d;
}

// -------------------------------------------------------------- system info

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    std::size_t b = 0;
    while (b < s.size() && s[b] == ' ') ++b;
    return s.substr(b);
}

#if defined(__APPLE__) || defined(__linux__)
std::string shell(const char* cmd) {
    std::string out;
    if (FILE* p = popen(cmd, "r")) {
        char buf[256];
        if (std::fgets(buf, sizeof(buf), p) != nullptr) out = buf;
        pclose(p);
    }
    return trim(out);
}
#endif

std::string cpuModel() {
    std::string out;
#ifdef __APPLE__
    out = shell("sysctl -n machdep.cpu.brand_string 2>/dev/null");
#elif defined(__linux__)
    out = shell("grep -m1 'model name' /proc/cpuinfo 2>/dev/null | cut -d: -f2");
#endif
    return out.empty() ? "unknown" : out;
}

double ramGb() {
#ifdef __APPLE__
    std::uint64_t mem = 0;
    std::size_t len = sizeof(mem);
    if (sysctlbyname("hw.memsize", &mem, &len, nullptr, 0) == 0) {
        return static_cast<double>(mem) / (1024.0 * 1024.0 * 1024.0);
    }
#else
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long psize = sysconf(_SC_PAGE_SIZE);
    if (pages > 0 && psize > 0) {
        return static_cast<double>(pages) * static_cast<double>(psize) / (1024.0 * 1024.0 * 1024.0);
    }
#endif
    return 0.0;
}

std::string osName() {
    struct utsname u {};
    if (uname(&u) == 0) return std::string(u.sysname) + " " + u.release + " " + u.machine;
    return "unknown";
}

std::string today() {
    const std::time_t t = std::time(nullptr);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d", std::localtime(&t));
    return buf;
}

// Resident set size in bytes.
std::size_t rssBytes() {
#ifdef __APPLE__
    mach_task_basic_info info{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info),
                  &count) == KERN_SUCCESS) {
        return static_cast<std::size_t>(info.resident_size);
    }
    return 0;
#else
    std::ifstream f("/proc/self/statm");
    std::size_t total = 0, resident = 0;
    if (f >> total >> resident) return resident * static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
    return 0;
#endif
}

bool optimizedBuild() {
#if defined(NDEBUG) && defined(__OPTIMIZE__)
    return true;
#else
    return false;
#endif
}

std::vector<std::pair<std::string, std::string>> headerInfo(const Config& c, const Data& d) {
    char ram[32];
    std::snprintf(ram, sizeof(ram), "%.0f GB", ramGb());
    const std::string flags = std::string(LATTICE_BENCH_BUILD_TYPE) + " " + LATTICE_BENCH_CXX_FLAGS;
    std::string ds;
    if (c.dataset == "synthetic") {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "synthetic (%zu clusters, sigma %.3g)", c.clusters, c.sigma);
        ds = buf;
    } else {
        ds = "fvecs (" + std::filesystem::path(c.base_path).filename().string() + ")";
    }
    return {
        {"date", today()},
        {"cpu", cpuModel()},
        {"cores", std::to_string(std::thread::hardware_concurrency())},
        {"ram", ram},
        {"os", osName()},
        {"compiler", __VERSION__},
        {"build", flags},
        {"dataset", ds},
        {"n", std::to_string(d.n)},
        {"dim", std::to_string(d.dim)},
        {"nq", std::to_string(d.nq)},
        {"k", std::to_string(c.k)},
        {"metric", c.metric},
        {"seed", std::to_string(c.seed)},
        {"threads", "single-threaded"},
    };
}

// ----------------------------------------------------------------- measuring

struct Row {
    std::string index;
    std::size_t M = 0, ef_construction = 0, ef_search = 0;
    int heuristic = 0;
    double build_s = 0, inserts_per_s = 0, recall = 0, qps = 0, p50 = 0, p95 = 0, p99 = 0;
    double rss_build_mb = 0;
    std::size_t index_bytes = 0;
    double bytes_per_vector = 0;
};

double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const double pos = p * static_cast<double>(v.size() - 1);
    const auto lo = static_cast<std::size_t>(std::floor(pos));
    const auto hi = static_cast<std::size_t>(std::ceil(pos));
    return v[lo] + (v[hi] - v[lo]) * (pos - static_cast<double>(lo));
}

// Runs `searchFn(query_ptr)` over all queries: one discarded warm-up pass,
// then `runs` timed passes; returns per-query latencies (ms) of the median
// pass (by total time) and its QPS. `hits_out` receives results of the last pass.
template <typename SearchFn>
void timedPasses(const Data& d, std::size_t runs, SearchFn&& searchFn,
                 std::vector<std::vector<Hit>>& hits_out, double& qps, std::vector<double>& lat_ms) {
    auto pass = [&](std::vector<double>* lat, std::vector<std::vector<Hit>>* hits) {
        double total = 0.0;
        for (std::size_t qi = 0; qi < d.nq; ++qi) {
            const float* q = &d.queries[qi * d.dim];
            const auto t0 = Clock::now();
            auto res = searchFn(q);
            const auto t1 = Clock::now();
            const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
            total += ms;
            if (lat != nullptr) lat->push_back(ms);
            if (hits != nullptr) (*hits)[qi] = std::move(res);
        }
        return total;
    };

    hits_out.assign(d.nq, {});
    (void)pass(nullptr, nullptr);  // warm-up, discarded

    std::vector<std::pair<double, std::vector<double>>> results;
    for (std::size_t r = 0; r < runs; ++r) {
        std::vector<double> lat;
        lat.reserve(d.nq);
        const double total = pass(&lat, r + 1 == runs ? &hits_out : nullptr);
        results.emplace_back(total, std::move(lat));
    }
    std::sort(results.begin(), results.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    const auto& med = results[(results.size() - 1) / 2];
    lat_ms = med.second;
    qps = med.first > 0.0 ? static_cast<double>(d.nq) / (med.first / 1000.0) : 0.0;
}

[[maybe_unused]] double recallAtK(const std::vector<std::vector<Hit>>& hits,
                 const std::vector<std::vector<std::size_t>>& truth, std::size_t k) {
    double sum = 0.0;
    std::size_t counted = 0;
    for (std::size_t qi = 0; qi < truth.size(); ++qi) {
        const std::size_t denom = std::min(k, truth[qi].size());
        if (denom == 0) continue;
        std::unordered_set<std::size_t> gt(
            truth[qi].begin(), truth[qi].begin() + static_cast<std::ptrdiff_t>(denom));
        std::size_t found = 0;
        for (std::size_t i = 0; i < hits[qi].size() && i < k; ++i) {
            if (gt.count(hits[qi][i].slot) != 0) ++found;
        }
        sum += static_cast<double>(found) / static_cast<double>(denom);
        ++counted;
    }
    return counted == 0 ? 0.0 : sum / static_cast<double>(counted);
}

void fillTiming(Row& r, double qps, const std::vector<double>& lat) {
    r.qps = qps;
    r.p50 = percentile(lat, 0.50);
    r.p95 = percentile(lat, 0.95);
    r.p99 = percentile(lat, 0.99);
}

// Adds every base vector to `eng`; returns build seconds.
double buildEngine(SearchEngine& eng, const Data& d) {
    eng.reserve(d.n, d.dim);
    const auto t0 = Clock::now();
    for (std::size_t i = 0; i < d.n; ++i) eng.add(i, &d.base[i * d.dim], d.dim);
    const auto t1 = Clock::now();
    return std::chrono::duration<double>(t1 - t0).count();
}

// ------------------------------------------------------------------- output

const char* kCsvHeader =
    "label,dataset,n,dim,nq,k,metric,index,M,ef_construction,ef_search,heuristic,build_s,"
    "inserts_per_s,recall,qps,p50_ms,p95_ms,p99_ms,rss_build_mb,index_bytes,bytes_per_vector";

std::string csvEscape(const std::string& s) {
    if (s.find_first_of(",\"\n") == std::string::npos) return s;
    std::string o = "\"";
    for (char ch : s) {
        if (ch == '"') o += '"';
        o += ch;
    }
    return o + "\"";
}

void writeCsv(const Config& c, const Data& d, const std::vector<Row>& rows) {
    if (c.csv.empty()) return;
    bool fresh = true;
    {
        std::ifstream probe(c.csv, std::ios::binary | std::ios::ate);
        fresh = !probe || probe.tellg() == 0;
    }
    std::ofstream out(c.csv, std::ios::app);
    if (!out) throw std::runtime_error("cannot write " + c.csv);
    if (fresh) out << kCsvHeader << "\n";
    char buf[512];
    for (const auto& r : rows) {
        out << csvEscape(c.label) << ',' << c.dataset << ',' << d.n << ',' << d.dim << ',' << d.nq
            << ',' << c.k << ',' << c.metric << ',' << r.index << ',';
        if (r.index == "hnsw") {
            out << r.M << ',' << r.ef_construction << ',' << r.ef_search << ',' << r.heuristic;
        } else {
            out << ",,,";
        }
        std::snprintf(buf, sizeof(buf), ",%.4f,%.1f,%.4f,%.1f,%.4f,%.4f,%.4f,%.1f,%zu,%.1f\n",
                      r.build_s, r.inserts_per_s, r.recall, r.qps, r.p50, r.p95, r.p99,
                      r.rss_build_mb, r.index_bytes, r.bytes_per_vector);
        out << buf;
    }
}

std::string fmtRow(const Row& r, bool md) {
    char buf[512];
    const char* sep = md ? " | " : "  ";
    const std::string cfg = r.index == "hnsw"
        ? "hnsw M=" + std::to_string(r.M) + " h=" + std::to_string(r.heuristic)
        : std::string("flat");
    const std::string ef = r.index == "hnsw" ? std::to_string(r.ef_search) : "-";
    std::snprintf(buf, sizeof(buf),
                  "%s%s%s%s%.4f%s%.1f%s%.3f%s%.3f%s%.3f%s%.2f%s%.1f%s%.1f%s%.0f",
                  cfg.c_str(), sep, ef.c_str(), sep, r.recall, sep, r.qps, sep, r.p50, sep, r.p95,
                  sep, r.p99, sep, r.build_s, sep, r.inserts_per_s, sep, r.rss_build_mb, sep,
                  r.bytes_per_vector);
    return md ? "| " + std::string(buf) + " |" : std::string(buf);
}

const char* const kColumns[] = {"index", "ef_search", "recall@k", "QPS", "p50 ms", "p95 ms",
                                "p99 ms", "build s", "inserts/s", "RSS delta MB", "bytes/vec"};
constexpr std::size_t kNumColumns = sizeof(kColumns) / sizeof(kColumns[0]);

void writeMarkdown(const Config& c, const Data& d, const std::vector<Row>& rows) {
    if (c.md.empty()) return;
    std::ofstream out(c.md);
    if (!out) throw std::runtime_error("cannot write " + c.md);
    out << "### " << (c.label.empty() ? c.dataset : c.label) << "\n\n";
    for (const auto& kv : headerInfo(c, d)) out << "- " << kv.first << ": " << kv.second << "\n";
    out << "\n|";
    for (const char* col : kColumns) out << ' ' << col << " |";
    out << "\n|";
    for (std::size_t i = 0; i < kNumColumns; ++i) out << "---|";
    out << "\n";
    for (const auto& r : rows) out << fmtRow(r, true) << "\n";
    out << "\n";
}

}  // namespace

int main(int argc, char** argv) {
    Config c;
    try {
        if (!parseArgs(argc, argv, c)) {
            usage();
            return 2;
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "bad argument: %s\n", e.what());
        usage();
        return 2;
    }
    if (!optimizedBuild()) {
        std::fprintf(stderr,
                     "WARNING: built without NDEBUG/optimisation (build type '%s'); timings are "
                     "not meaningful. Use -DCMAKE_BUILD_TYPE=Release.\n",
                     LATTICE_BENCH_BUILD_TYPE);
    }

    const bool want_hnsw = c.index == "hnsw" || c.index == "both";
    const bool want_flat = c.index == "flat" || c.index == "both";
#if !LATTICE_BENCH_HAS_HNSW
    if (want_hnsw) {
        std::printf("HNSW not built\n");
        if (!want_flat) return 0;
    }
#endif

    try {
        Data d = c.dataset == "fvecs" ? loadFvecs(c) : makeSynthetic(c);
        const bool cosine = c.metric == "cosine";
        const MetricType metric = cosine ? MetricType::Cosine : MetricType::Euclidean;
        if (cosine) {
            for (std::size_t i = 0; i < d.n; ++i) kernels::normalize(&d.base[i * d.dim], d.dim);
            for (std::size_t i = 0; i < d.nq; ++i) kernels::normalize(&d.queries[i * d.dim], d.dim);
        }

        const auto info = headerInfo(c, d);
        std::printf("lattice_bench\n");
        for (const auto& kv : info) std::printf("%-9s %s\n", (kv.first + ":").c_str(), kv.second.c_str());
        std::printf("\ncolumns: ");
        for (const char* col : kColumns) std::printf("%s | ", col);
        std::printf("\n");

        std::vector<Row> rows;
        std::vector<std::vector<std::size_t>> truth(d.nq);

        // ---- Flat: build, ground truth, timing.
        {
            FlatSearch flat(metric);
            const std::size_t rss0 = rssBytes();
            const double build_s = buildEngine(flat, d);
            const std::size_t rss1 = rssBytes();

            std::vector<std::vector<Hit>> hits;
            double qps = 0.0;
            std::vector<double> lat;
            timedPasses(d, want_flat ? c.runs : 1,
                        [&](const float* q) { return flat.search(q, d.dim, c.k); }, hits, qps, lat);
            for (std::size_t qi = 0; qi < d.nq; ++qi) {
                for (const auto& h : hits[qi]) truth[qi].push_back(h.slot);
            }
            if (want_flat) {
                Row r;
                r.index = "flat";
                r.build_s = build_s;
                r.inserts_per_s = build_s > 0 ? static_cast<double>(d.n) / build_s : 0.0;
                r.recall = 1.0;
                fillTiming(r, qps, lat);
                r.rss_build_mb = static_cast<double>(rss1 > rss0 ? rss1 - rss0 : 0) / (1024.0 * 1024.0);
                r.index_bytes = d.n * d.dim * sizeof(float);
                r.bytes_per_vector = static_cast<double>(r.index_bytes) / static_cast<double>(d.n);
                rows.push_back(r);
                std::printf("%s\n", fmtRow(r, false).c_str());
            }
        }

#if LATTICE_BENCH_HAS_HNSW
        if (want_hnsw) {
            for (const std::size_t M : c.M) {
                for (const int heur : c.heuristic) {
                    HnswParams params;
                    params.M = M;
                    params.ef_construction = c.ef_construction;
                    params.ef_search = c.ef_search.front();
                    params.seed = c.seed;
                    params.heuristic = heur != 0;
                    HnswSearch hnsw(metric, params);

                    const std::size_t rss0 = rssBytes();
                    const double build_s = buildEngine(hnsw, d);
                    const std::size_t rss1 = rssBytes();
                    std::fprintf(stderr, "built hnsw M=%zu heuristic=%d in %.2fs (max level %zu)\n",
                                 M, heur, build_s, hnsw.maxLevel());

                    for (const std::size_t ef : c.ef_search) {
                        std::vector<std::vector<Hit>> hits;
                        double qps = 0.0;
                        std::vector<double> lat;
                        timedPasses(d, c.runs,
                                    [&](const float* q) { return hnsw.search(q, d.dim, c.k, ef); },
                                    hits, qps, lat);
                        Row r;
                        r.index = "hnsw";
                        r.M = M;
                        r.ef_construction = c.ef_construction;
                        r.ef_search = ef;
                        r.heuristic = heur;
                        r.build_s = build_s;
                        r.inserts_per_s = build_s > 0 ? static_cast<double>(d.n) / build_s : 0.0;
                        r.recall = recallAtK(hits, truth, c.k);
                        fillTiming(r, qps, lat);
                        r.rss_build_mb =
                            static_cast<double>(rss1 > rss0 ? rss1 - rss0 : 0) / (1024.0 * 1024.0);
                        r.index_bytes = hnsw.memoryBytes();
                        r.bytes_per_vector =
                            static_cast<double>(r.index_bytes) / static_cast<double>(d.n);
                        rows.push_back(r);
                        std::printf("%s\n", fmtRow(r, false).c_str());
                    }
                }
            }
        }
#endif

        writeCsv(c, d, rows);
        writeMarkdown(c, d, rows);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
    return 0;
}
