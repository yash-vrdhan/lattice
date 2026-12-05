import { StorageAdapter } from '../types';

export class OPFSStorageAdapter implements StorageAdapter {
  private directoryPath: string;

  constructor(directoryPath: string = 'lattice') {
    this.directoryPath = directoryPath;
  }

  private async getDirectory(): Promise<FileSystemDirectoryHandle> {
    if (typeof navigator === 'undefined' || !navigator.storage || !navigator.storage.getDirectory) {
      throw new Error('OPFS (Origin Private File System) is not supported in this browser.');
    }
    const root = await navigator.storage.getDirectory();
    return root.getDirectoryHandle(this.directoryPath, { create: true });
  }

  async save(key: string, data: Uint8Array): Promise<void> {
    const dir = await this.getDirectory();
    const fileHandle = await dir.getFileHandle(`${key}.latc`, { create: true });
    const writable = await fileHandle.createWritable();
    await writable.write(data);
    await writable.close();
  }

  async load(key: string): Promise<Uint8Array | null> {
    try {
      const dir = await this.getDirectory();
      const fileHandle = await dir.getFileHandle(`${key}.latc`, { create: false });
      const file = await fileHandle.getFile();
      const buffer = await file.arrayBuffer();
      return new Uint8Array(buffer);
    } catch {
      return null;
    }
  }

  async delete(key: string): Promise<boolean> {
    try {
      const dir = await this.getDirectory();
      await dir.removeEntry(`${key}.latc`);
      return true;
    } catch {
      return false;
    }
  }

  async listKeys(): Promise<string[]> {
    const keys: string[] = [];
    try {
      const dir = await this.getDirectory();
      // @ts-ignore - async iterator for FileSystemDirectoryHandle
      for await (const [name, handle] of dir.entries()) {
        if (handle.kind === 'file' && name.endsWith('.latc')) {
          keys.push(name.slice(0, -5));
        }
      }
    } catch {
      // ignore
    }
    return keys;
  }
}
