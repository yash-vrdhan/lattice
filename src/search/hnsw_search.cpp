#include <lattice/search/hnsw_search.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <stdexcept>
#include <string>

#include <lattice/distance/kernels.hpp>

namespace lattice {

HnswSearch::HnswSearch(MetricType metric, HnswParams params)
    : metric_(metric),
      params_(params),
      m0_(2 * params.M),
      level_mult_(params.M >= 2 ? 1.0 / std::log(static_cast<double>(params.M)) : 0.0),
      rng_(params.seed) {
    if (metric_ == MetricType::DotProduct) {
        throw std::invalid_argument("HNSW does not support the dot product metric");
    }
    if (params_.M < 2) {
        throw std::invalid_argument("HNSW M must be at least 2");
    }
    if (params_.M > 1024) {
        throw std::invalid_argument("HNSW M is too large");
    }
    if (params_.ef_construction == 0 || params_.ef_search == 0) {
        throw std::invalid_argument("HNSW ef must be at least 1");
    }
}

float HnswSearch::distance(const float* a, const float* b) const noexcept {
    return metric_ == MetricType::Euclidean ? kernels::l2sq(a, b, dim_)
                                            : 1.0F - kernels::dot(a, b, dim_);
}

std::size_t HnswSearch::drawLevel() {
    // U in (0, 1]; built by hand because std::uniform_real_distribution is
    // implementation-defined and would break cross-platform determinism.
    const double u = static_cast<double>((rng_() >> 11) + 1) * (1.0 / 9007199254740992.0);
    return static_cast<std::size_t>(-std::log(u) * level_mult_);
}

std::uint32_t* HnswSearch::links(std::uint32_t node, std::size_t level) noexcept {
    if (level == 0) {
        return level0_.data() + static_cast<std::size_t>(node) * (m0_ + 1);
    }
    return upper_[node].data() + (level - 1) * (params_.M + 1);
}

const std::uint32_t* HnswSearch::links(std::uint32_t node, std::size_t level) const noexcept {
    if (level == 0) {
        return level0_.data() + static_cast<std::size_t>(node) * (m0_ + 1);
    }
    return upper_[node].data() + (level - 1) * (params_.M + 1);
}

std::uint32_t HnswSearch::nextEpoch() const noexcept {
    if (++epoch_ == 0) {  // wrapped: stale tags could alias the new epoch
        std::fill(visited_.begin(), visited_.end(), 0U);
        epoch_ = 1;
    }
    return epoch_;
}

void HnswSearch::searchLayer(const float* q, const std::vector<Cand>& eps, std::size_t ef,
                             std::size_t level, const SlotFilter* filter,
                             std::vector<Cand>& out) const {
    const std::uint32_t epoch = nextEpoch();
    std::priority_queue<Cand, std::vector<Cand>, std::greater<Cand>> candidates;
    std::priority_queue<Cand> results;  // max-heap: top = worst kept

    const auto accepts = [filter](std::uint32_t node) {
        return filter == nullptr || (*filter)(node);
    };
    const auto offer = [&](const Cand& c) {
        if (accepts(c.second)) {
            results.push(c);
            if (results.size() > ef) {
                results.pop();
            }
        }
    };

    for (const Cand& ep : eps) {
        if (visited_[ep.second] == epoch) {
            continue;
        }
        visited_[ep.second] = epoch;
        candidates.push(ep);
        offer(ep);
    }

    while (!candidates.empty()) {
        const Cand c = candidates.top();
        if (results.size() >= ef && c.first > results.top().first) {
            break;
        }
        candidates.pop();

        const std::uint32_t* nb = links(c.second, level);
        const std::uint32_t count = nb[0];
        for (std::uint32_t i = 1; i <= count; ++i) {
            const std::uint32_t n = nb[i];
            if (visited_[n] == epoch) {
                continue;
            }
            visited_[n] = epoch;
            const float d = distance(q, data_.data() + static_cast<std::size_t>(n) * dim_);
            if (results.size() < ef || d < results.top().first) {
                candidates.push({d, n});
                offer({d, n});
            }
        }
    }

    out.resize(results.size());
    for (std::size_t i = out.size(); i-- > 0;) {
        out[i] = results.top();
        results.pop();
    }
}

HnswSearch::Cand HnswSearch::greedyClosest(const float* q, Cand ep, std::size_t level) const {
    bool changed = true;
    while (changed) {
        changed = false;
        const std::uint32_t* nb = links(ep.second, level);
        const std::uint32_t count = nb[0];
        for (std::uint32_t i = 1; i <= count; ++i) {
            const float d = distance(q, data_.data() + static_cast<std::size_t>(nb[i]) * dim_);
            if (d < ep.first) {
                ep = {d, nb[i]};
                changed = true;
            }
        }
    }
    return ep;
}

std::vector<HnswSearch::Cand> HnswSearch::selectNeighbours(const std::vector<Cand>& cands,
                                                           std::size_t cap) const {
    if (cands.size() <= cap) {
        return cands;
    }
    if (!params_.heuristic) {
        return std::vector<Cand>(cands.begin(), cands.begin() + static_cast<std::ptrdiff_t>(cap));
    }

    // Algorithm 4: keep e only if it is closer to the base than to every
    // already-selected neighbour; discarded candidates refill up to `cap`
    // (keepPrunedConnections), nearest first.
    std::vector<Cand> selected;
    std::vector<Cand> pruned;
    selected.reserve(cap);
    for (const Cand& e : cands) {
        if (selected.size() >= cap) {
            break;
        }
        const float* ev = data_.data() + static_cast<std::size_t>(e.second) * dim_;
        bool good = true;
        for (const Cand& r : selected) {
            if (distance(ev, data_.data() + static_cast<std::size_t>(r.second) * dim_) <= e.first) {
                good = false;
                break;
            }
        }
        if (good) {
            selected.push_back(e);
        } else {
            pruned.push_back(e);
        }
    }
    for (std::size_t i = 0; i < pruned.size() && selected.size() < cap; ++i) {
        selected.push_back(pruned[i]);
    }
    return selected;
}

void HnswSearch::setLinks(std::uint32_t node, std::size_t level, const std::vector<Cand>& chosen) {
    std::uint32_t* nb = links(node, level);
    nb[0] = static_cast<std::uint32_t>(chosen.size());
    for (std::size_t i = 0; i < chosen.size(); ++i) {
        nb[i + 1] = chosen[i].second;
    }
}

void HnswSearch::addReverseLink(std::uint32_t neighbour, std::uint32_t node, std::size_t level) {
    std::uint32_t* nb = links(neighbour, level);
    const std::size_t cap = maxLinks(level);
    const std::uint32_t count = nb[0];
    if (count < cap) {
        nb[count + 1] = node;
        nb[0] = count + 1;
        return;
    }
    // Full: re-select among existing links plus the new one.
    const float* base = data_.data() + static_cast<std::size_t>(neighbour) * dim_;
    std::vector<Cand> cands;
    cands.reserve(count + 1);
    cands.emplace_back(distance(base, data_.data() + static_cast<std::size_t>(node) * dim_), node);
    for (std::uint32_t i = 1; i <= count; ++i) {
        cands.emplace_back(distance(base, data_.data() + static_cast<std::size_t>(nb[i]) * dim_),
                           nb[i]);
    }
    std::sort(cands.begin(), cands.end());
    setLinks(neighbour, level, selectNeighbours(cands, cap));
}

void HnswSearch::add(std::size_t slot, const float* vec, std::size_t dim) {
    if (slot != count_) {
        throw std::invalid_argument("slot must equal size()");
    }
    if (dim == 0) {
        throw std::invalid_argument("vector dimension cannot be zero");
    }
    if (count_ == 0) {
        dim_ = dim;
    } else if (dim != dim_) {
        throw std::invalid_argument("vector dimension mismatch");
    }
    if (count_ >= std::numeric_limits<std::uint32_t>::max()) {
        throw std::length_error("HNSW index is full");
    }

    const std::size_t level = drawLevel();
    const auto node = static_cast<std::uint32_t>(count_);

    data_.insert(data_.end(), vec, vec + dim);
    level0_.resize(level0_.size() + m0_ + 1, 0U);
    node_level_.push_back(static_cast<std::uint8_t>(std::min<std::size_t>(level, 255)));
    upper_.emplace_back();
    if (level > 0) {
        upper_.back().assign(level * (params_.M + 1), 0U);
    }
    visited_.push_back(0U);
    ++count_;

    if (count_ == 1) {
        entry_ = node;
        max_level_ = level;
        return;
    }

    const float* q = data_.data() + static_cast<std::size_t>(node) * dim_;
    Cand ep{distance(q, data_.data() + static_cast<std::size_t>(entry_) * dim_), entry_};
    for (std::size_t l = max_level_; l > level; --l) {
        ep = greedyClosest(q, ep, l);
    }

    std::vector<Cand> eps{ep};
    std::vector<Cand> found;
    for (std::size_t l = std::min(level, max_level_) + 1; l-- > 0;) {
        searchLayer(q, eps, params_.ef_construction, l, nullptr, found);
        // The new node is not linked yet, so `found` never contains it.
        const std::vector<Cand> chosen = selectNeighbours(found, params_.M);
        setLinks(node, l, chosen);
        for (const Cand& c : chosen) {
            addReverseLink(c.second, node, l);
        }
        eps = found;
    }

    if (level > max_level_) {
        max_level_ = level;
        entry_ = node;
    }
}

std::vector<Hit> HnswSearch::search(const float* q, std::size_t dim, std::size_t k,
                                    const SlotFilter* filter) const {
    return search(q, dim, k, params_.ef_search, filter);
}

std::vector<Hit> HnswSearch::search(const float* q, std::size_t dim, std::size_t k,
                                    std::size_t ef_search, const SlotFilter* filter) const {
    if (count_ == 0 || k == 0) {
        return {};
    }
    if (dim != dim_) {
        throw std::invalid_argument("query dimension mismatch");
    }

    Cand ep{distance(q, data_.data() + static_cast<std::size_t>(entry_) * dim_), entry_};
    for (std::size_t l = max_level_; l > 0; --l) {
        ep = greedyClosest(q, ep, l);
    }

    std::vector<Cand> found;
    searchLayer(q, {ep}, std::max(ef_search, k), 0, filter, found);

    const std::size_t n = std::min(k, found.size());
    std::vector<Hit> hits;
    hits.reserve(n);
    const bool euclidean = metric_ == MetricType::Euclidean;
    for (std::size_t i = 0; i < n; ++i) {
        const float d = found[i].first;
        float score;
        if (euclidean) {
            score = std::sqrt(std::max(d, 0.0F));
        } else {
            // Recompute the dot so scores are bit-identical to FlatSearch.
            score = kernels::dot(q, data_.data() + static_cast<std::size_t>(found[i].second) * dim_,
                                 dim_);
        }
        hits.push_back(Hit{found[i].second, score});
    }
    return hits;
}

const float* HnswSearch::vector(std::size_t slot) const {
    if (slot >= count_) {
        throw std::out_of_range("slot out of range");
    }
    return data_.data() + slot * dim_;
}

void HnswSearch::update(std::size_t, const float*, std::size_t) {
    throw std::logic_error("HNSW index is insert-only: update is not supported");
}

void HnswSearch::removeSwap(std::size_t) {
    throw std::logic_error("HNSW index is insert-only: removeSwap is not supported");
}

void HnswSearch::clear() {
    data_.clear();
    level0_.clear();
    node_level_.clear();
    upper_.clear();
    visited_.clear();
    count_ = 0;
    dim_ = 0;
    entry_ = 0;
    max_level_ = 0;
    epoch_ = 0;
    rng_.seed(params_.seed);  // an emptied index rebuilds identically
}

void HnswSearch::reserve(std::size_t n, std::size_t dim) {
    data_.reserve(n * dim);
    level0_.reserve(n * (m0_ + 1));
    node_level_.reserve(n);
    upper_.reserve(n);
    visited_.reserve(n);
}

void HnswSearch::setEfSearch(std::size_t ef) {
    if (ef == 0) {
        throw std::invalid_argument("HNSW ef must be at least 1");
    }
    params_.ef_search = ef;
}

std::size_t HnswSearch::memoryBytes() const noexcept {
    std::size_t bytes = data_.capacity() * sizeof(float) +
                        level0_.capacity() * sizeof(std::uint32_t) +
                        node_level_.capacity() * sizeof(std::uint8_t) +
                        upper_.capacity() * sizeof(std::vector<std::uint32_t>);
    for (const auto& u : upper_) {
        bytes += u.capacity() * sizeof(std::uint32_t);
    }
    return bytes;
}

}  // namespace lattice
