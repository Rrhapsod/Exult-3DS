/*
 *  n3ds_fs.cc - File reading and writing for the Nintendo 3DS port.
 *
 *  Copyright (C) 2026  The Exult Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */

#ifdef __3DS__

#	include "n3ds_fs.h"

#	include <algorithm>
#	include <cerrno>
#	include <cstdio>
#	include <cstring>
#	include <fstream>
#	include <iostream>
#	include <iterator>
#	include <map>
#	include <memory>
#	include <set>
#	include <streambuf>
#	include <string>
#	include <vector>

#	include <dirent.h>
#	include <fcntl.h>
#	include <malloc.h>
#	include <sys/stat.h>
#	include <sys/iosupport.h>
#	include <unistd.h>

/*
 *  The 3DS file-system service only allows a small number of files to be
 *  open at the same time, and Exult likes to keep every data file it has
 *  ever touched open (shapes, fonts, the map, ...). Once the limit is hit,
 *  every further open fails and the game dies. So on the 3DS a file is read
 *  into memory in one go and closed immediately; what Exult gets back is a
 *  stream over that buffer. This also makes the SD card access pattern
 *  (one big read instead of thousands of tiny seeks) a lot friendlier.
 */

namespace {

	using Contents = std::shared_ptr<std::vector<char>>;

	class Membuf : public std::streambuf {
	public:
		// The contents may be shared with the cache below; a stream only
		// reads them.
		explicit Membuf(Contents d) : data(std::move(d)) {
			char* b = data->data();
			setg(b, b, b + data->size());
		}

	protected:
		pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode which) override {
			if (!(which & std::ios_base::in)) {
				return pos_type(off_type(-1));
			}
			off_type base;
			switch (dir) {
			case std::ios_base::beg:
				base = 0;
				break;
			case std::ios_base::cur:
				base = gptr() - eback();
				break;
			case std::ios_base::end:
				base = egptr() - eback();
				break;
			default:
				return pos_type(off_type(-1));
			}
			const off_type np = base + off;
			if (np < 0 || np > egptr() - eback()) {
				return pos_type(off_type(-1));
			}
			setg(eback(), eback() + np, egptr());
			return pos_type(np);
		}

		pos_type seekpos(pos_type pos, std::ios_base::openmode which) override {
			return seekoff(off_type(pos), std::ios_base::beg, which);
		}

	private:
		Contents data;
	};

	class Memistream : public std::istream {
	public:
		explicit Memistream(Contents d) : std::istream(nullptr), buf(std::move(d)) {
			rdbuf(&buf);
		}

	private:
		Membuf buf;
	};

	/*
	 *  A file that is too large to keep in memory: it is read in large
	 *  blocks, and only the ones used last are kept.
	 */
	class Paged_file {
	public:
		using Block = std::shared_ptr<std::vector<char>>;

		static constexpr size_t block_size = 64 * 1024;
		static constexpr size_t max_blocks = 24;

		Paged_file(FILE* f, size_t sz) : file(f), size(sz) {
			std::setvbuf(file, nullptr, _IONBF, 0);
		}

		Paged_file(const Paged_file&)            = delete;
		Paged_file& operator=(const Paged_file&) = delete;

		~Paged_file() {
			std::fclose(file);
		}

		size_t get_size() const {
			return size;
		}

		Block get(size_t num) {
			if (const auto it = blocks.find(num); it != blocks.end()) {
				it->second.used = ++uses;
				return it->second.data;
			}
			const size_t at   = num * block_size;
			const auto   data = std::make_shared<std::vector<char>>(std::min(block_size, size - at));
			if (std::fseek(file, at, SEEK_SET) != 0 || std::fread(data->data(), 1, data->size(), file) != data->size()) {
				return nullptr;
			}
			if (blocks.size() >= max_blocks) {
				blocks.erase(std::min_element(blocks.begin(), blocks.end(), [](const auto& a, const auto& b) {
					return a.second.used < b.second.used;
				}));
			}
			blocks[num] = {data, ++uses};
			return data;
		}

	private:
		struct Entry {
			Block    data;
			unsigned used;
		};

		FILE*                   file;
		size_t                  size;
		std::map<size_t, Entry> blocks;
		unsigned                uses = 0;
	};

	class Pagedbuf : public std::streambuf {
	public:
		explicit Pagedbuf(std::shared_ptr<Paged_file> f) : file(std::move(f)) {}

	protected:
		int_type underflow() override {
			const size_t at = position();
			if (at >= file->get_size()) {
				return traits_type::eof();
			}
			const size_t num = at / Paged_file::block_size;
			auto         got = file->get(num);
			if (!got) {
				return traits_type::eof();
			}
			block   = std::move(got);
			start   = num * Paged_file::block_size;
			char* b = block->data();
			setg(b, b + (at - start), b + block->size());
			return traits_type::to_int_type(*gptr());
		}

		pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode which) override {
			if (!(which & std::ios_base::in)) {
				return pos_type(off_type(-1));
			}
			const off_type size = file->get_size();
			const off_type base = dir == std::ios_base::beg ? 0 : dir == std::ios_base::end ? size : off_type(position());
			const off_type np   = base + off;
			if (np < 0 || np > size) {
				return pos_type(off_type(-1));
			}
			const off_type in_block = np - off_type(start);
			if (block && in_block >= 0 && in_block < off_type(block->size())) {
				setg(eback(), eback() + in_block, egptr());
			} else {
				block = nullptr;
				start = np;
				setg(nullptr, nullptr, nullptr);
			}
			return pos_type(np);
		}

		pos_type seekpos(pos_type pos, std::ios_base::openmode which) override {
			return seekoff(off_type(pos), std::ios_base::beg, which);
		}

	private:
		size_t position() const {
			return start + (gptr() - eback());
		}

		std::shared_ptr<Paged_file> file;
		Paged_file::Block           block;        // What the pointers of the base are in.
		size_t                      start = 0;    // Its place in the file.
	};

	class Pagedstream : public std::istream {
	public:
		explicit Pagedstream(std::shared_ptr<Paged_file> f) : std::istream(nullptr), buf(std::move(f)) {
			rdbuf(&buf);
		}

	private:
		Pagedbuf buf;
	};

	std::map<std::string, std::shared_ptr<Paged_file>> paged_files;

	int open_handles() {
		int n = 0;
		for (int fd = 0; fd < 1024; fd++) {
			if (__get_handle(fd) != nullptr) {
				n++;
			}
		}
		return n;
	}

	/*
	 *  The game being played lives in "gamedat": some 160 files of 2 KB on
	 *  average. Finding and opening a file on the SD card takes 60 to 90 ms, no
	 *  matter how small it is, so loading or saving a game took 15 seconds or
	 *  more. Here "gamedat" is kept in memory (about 400 KB) and goes to the
	 *  card as a single file, n3ds_flush_gamedat(). Savegames are the same as
	 *  everywhere else.
	 */
	struct Gamedat {
		std::map<std::string, Contents> files;
		bool                            changed = false;
	};

	std::map<std::string, Gamedat> gamedats;    // By directory, with the final slash.

	const char pack_name[]  = "all.dat";
	const char pack_new[]   = "all.new";
	const char pack_magic[] = "EXULT3DS GAMEDAT";    // 16 characters.

	// The last savegame touched: the list of games opens each one twice.
	std::string last_save_name;
	Contents    last_save;

	// The card does not tell upper from lower case.
	std::string cache_key(const char* name) {
		std::string key(name);
		for (char& c : key) {
			if (c >= 'A' && c <= 'Z') {
				c += 'a' - 'A';
			}
		}
		return key;
	}

	// Length of the "gamedat" directory in a file name, or 0.
	size_t gamedat_dir(const std::string& key) {
		static const std::string dir = "/gamedat/";
		const size_t             pos = key.find(dir);
		return pos == std::string::npos || pos + dir.size() == key.size() ? 0 : pos + dir.size();
	}

	bool is_savegame(const std::string& key) {
		return key.size() > 4 && key.compare(key.size() - 4, 4, ".sav") == 0;
	}

	/*
	 *  Exult looks for most files several times, first in the patch, and
	 *  each look takes some 30 ms. Nothing is added to these directories
	 *  while the game runs, so one listing answers all of that.
	 */
	using Listing = std::set<std::string>;
	std::map<std::string, Listing> listings;

	Listing* get_listing(const std::string& key) {
		const size_t end = key.rfind('/');
		if (end == std::string::npos || end + 1 == key.size()) {
			return nullptr;
		}
		const std::string dir = key.substr(0, end + 1);
		if (dir.compare(0, 5, "sdmc:") != 0
			|| (dir.find("/static/") == std::string::npos && dir.find("/patch/") == std::string::npos)) {
			return nullptr;
		}
		const auto it = listings.find(dir);
		if (it != listings.end()) {
			return &it->second;
		}
		Listing& names = listings[dir];
		if (DIR* d = opendir(dir.c_str())) {
			while (const dirent* entry = readdir(d)) {
				names.insert(cache_key(entry->d_name));
			}
			closedir(d);
		}
		return &names;
	}

	bool known_missing(const std::string& key) {
		const Listing* names = get_listing(key);
		return names != nullptr && names->count(key.substr(key.rfind('/') + 1)) == 0;
	}

	// Contents of files that are still open somewhere, to share them, and of
	// the small ones, which are read again and again.
	constexpr size_t                               small_file = 8 * 1024;
	std::map<std::string, std::weak_ptr<std::vector<char>>> open_files;
	std::map<std::string, Contents>                         small_files;

	void forget(const std::string& key) {
		open_files.erase(key);
		small_files.erase(key);
	}

	Contents read_file(const char* name) {
		struct stat info;
		const int   fd = open(name, O_RDONLY);
		if (fd < 0) {
			return nullptr;
		}
		Contents data;
		if (fstat(fd, &info) == 0 && S_ISREG(info.st_mode)) {
			data      = std::make_shared<std::vector<char>>(info.st_size);
			size_t at = 0;
			while (at < data->size()) {
				const ssize_t n = read(fd, data->data() + at, data->size() - at);
				if (n <= 0) {
					data = nullptr;
					break;
				}
				at += n;
			}
		}
		close(fd);
		return data;
	}

	// Write a whole file in one go.
	bool write_file(const char* name, const std::vector<char>& data) {
		const int fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0666);
		bool      ok = fd >= 0;
		size_t    at = 0;
		while (ok && at < data.size()) {
			const ssize_t n = write(fd, data.data() + at, data.size() - at);
			ok              = n > 0;
			at += ok ? n : 0;
		}
		if (fd >= 0 && close(fd) != 0) {
			ok = false;
		}
		if (!ok) {
			std::cerr << "3DS: cannot write " << name << ": " << std::strerror(errno) << " (errno " << errno << ")"
					  << std::endl;
			n3ds_fs_report("write failure");
		}
		return ok;
	}

	void put4(std::vector<char>& to, size_t n) {
		for (int i = 0; i < 4; i++) {
			to.push_back(static_cast<char>(n >> (8 * i)));
		}
	}

	// The pack: magic, total size, number of files; then for each file the
	// length of its name, its size, name and contents.
	std::vector<char> pack(const Gamedat& game) {
		size_t total = 24;
		for (const auto& [name, data] : game.files) {
			total += 8 + name.size() + data->size();
		}
		std::vector<char> out;
		out.reserve(total);
		out.insert(out.end(), pack_magic, pack_magic + 16);
		put4(out, total);
		put4(out, game.files.size());
		for (const auto& [name, data] : game.files) {
			put4(out, name.size());
			put4(out, data->size());
			out.insert(out.end(), name.begin(), name.end());
			out.insert(out.end(), data->begin(), data->end());
		}
		return out;
	}

	bool unpack(const std::string& name, Gamedat& game) {
		const Contents in = read_file(name.c_str());
		if (!in || in->size() < 24 || std::memcmp(in->data(), pack_magic, 16) != 0) {
			return false;
		}
		size_t     at   = 16;
		const auto get4 = [&]() {
			size_t n = 0;
			for (int i = 0; i < 4; i++) {
				n |= static_cast<size_t>(static_cast<unsigned char>((*in)[at++])) << (8 * i);
			}
			return n;
		};
		if (get4() != in->size()) {
			return false;
		}
		std::map<std::string, Contents> files;
		for (size_t count = get4(); count > 0; count--) {
			if (in->size() - at < 8) {
				return false;
			}
			const size_t namelen = get4();
			const size_t len     = get4();
			if (namelen > in->size() - at || len > in->size() - at - namelen) {
				return false;
			}
			const auto from = in->begin() + at;
			files[std::string(from, from + namelen)]
					= std::make_shared<std::vector<char>>(from + namelen, from + namelen + len);
			at += namelen + len;
		}
		game.files = std::move(files);
		return true;
	}

	// Files on their own, from an earlier version or copied from a computer.
	void import_files(const std::string& dir, const std::string& sub, Gamedat& game) {
		DIR* d = opendir((dir + sub).c_str());
		if (d == nullptr) {
			return;
		}
		std::vector<std::string> dirs;
		while (const dirent* entry = readdir(d)) {
			const std::string name = sub + cache_key(entry->d_name);
			if (entry->d_type == DT_DIR) {
				if (entry->d_name[0] != '.') {
					dirs.push_back(name + '/');
				}
			} else if (name != pack_name && name != pack_new) {
				if (auto data = read_file((dir + name).c_str())) {
					game.files[name] = std::move(data);
					game.changed     = true;
				}
			}
		}
		closedir(d);
		for (const auto& name : dirs) {
			import_files(dir, name, game);
		}
	}

	Gamedat& get_gamedat(const std::string& dir) {
		const auto it = gamedats.find(dir);
		if (it != gamedats.end()) {
			return it->second;
		}
		Gamedat& game = gamedats[dir];
		if (!unpack(dir + pack_name, game) && !unpack(dir + pack_new, game)) {
			import_files(dir, "", game);
		}
		std::cout << "3DS: " << game.files.size() << " files in " << dir << (game.changed ? " (imported)" : "") << std::endl;
		return game;
	}

	bool store_file(const std::string& name, std::vector<char>&& data) {
		const std::string key      = cache_key(name.c_str());
		const auto        contents = std::make_shared<std::vector<char>>(std::move(data));
		if (const size_t dir = gamedat_dir(key)) {
			Gamedat& game = get_gamedat(key.substr(0, dir));

			game.files[key.substr(dir)] = contents;
			game.changed                = true;
			return true;
		}
		forget(key);
		if (Listing* names = get_listing(key)) {
			names->insert(key.substr(key.rfind('/') + 1));
		}
		const bool ok = write_file(name.c_str(), *contents);
		if (is_savegame(key)) {
			last_save_name = key;
			last_save      = ok ? contents : nullptr;
		}
		return ok;
	}

	// A file being written: it stays in memory and goes to the card when the
	// stream is closed.
	class Outbuf : public std::streambuf {
	public:
		std::vector<char> data;

	protected:
		std::streamsize xsputn(const char* s, std::streamsize n) override {
			if (n <= 0) {
				return 0;
			}
			if (at + n > data.size()) {
				data.resize(at + n);
			}
			std::memcpy(data.data() + at, s, n);
			at += n;
			return n;
		}

		int_type overflow(int_type c) override {
			if (traits_type::eq_int_type(c, traits_type::eof())) {
				return traits_type::not_eof(c);
			}
			const char ch = traits_type::to_char_type(c);
			return xsputn(&ch, 1) == 1 ? c : traits_type::eof();
		}

		pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode which) override {
			off_type base = 0;
			if (dir == std::ios_base::cur) {
				base = at;
			} else if (dir == std::ios_base::end) {
				base = data.size();
			}
			if (!(which & std::ios_base::out) || base + off < 0) {
				return pos_type(off_type(-1));
			}
			at = base + off;    // May be past the end, as in a real file.
			return pos_type(off_type(at));
		}

		pos_type seekpos(pos_type pos, std::ios_base::openmode which) override {
			return seekoff(off_type(pos), std::ios_base::beg, which);
		}

	private:
		size_t at = 0;
	};

	class Memostream : public std::ostream {
	public:
		explicit Memostream(const char* n) : std::ostream(nullptr), name(n) {
			rdbuf(&buf);
		}

		~Memostream() override {
			store_file(name, std::move(buf.data));
		}

	private:
		Outbuf      buf;
		std::string name;
	};

}    // namespace

std::unique_ptr<std::ostream> n3ds_open_out(const char* name, std::ios_base::openmode mode) {
	(void)mode;    // Always binary and from scratch.
	const std::string key = cache_key(name);
	if (gamedat_dir(key) == 0) {
		// Find out now if it cannot be written; "gamedat" only goes to memory.
		const int fd = open(name, O_WRONLY | O_CREAT, 0666);
		if (fd < 0) {
			std::cerr << "3DS: cannot write " << name << ": " << std::strerror(errno) << " (errno " << errno << ")"
					  << std::endl;
			n3ds_fs_report("write failure");
			return nullptr;
		}
		close(fd);
	}
	return std::make_unique<Memostream>(name);
}

N3ds_file* n3ds_append(const char* name) {
	auto f  = std::make_unique<N3ds_file>();
	f->name = name;
	if (const auto old = n3ds_open_in(name, std::ios_base::in)) {
		f->data.assign(std::istreambuf_iterator<char>(*old), std::istreambuf_iterator<char>());
	}
	f->at = f->data.size();
	return f.release();
}

size_t fwrite(const void* from, size_t size, size_t count, N3ds_file* f) {
	const size_t n = size * count;
	if (f->at + n > f->data.size()) {
		f->data.resize(f->at + n);
	}
	std::memcpy(f->data.data() + f->at, from, n);
	f->at += n;
	return count;
}

int fseek(N3ds_file* f, long off, int whence) {
	const long base = whence == SEEK_CUR ? f->at : whence == SEEK_END ? f->data.size() : 0;
	if (base + off < 0) {
		return -1;
	}
	f->at = base + off;
	return 0;
}

long ftell(N3ds_file* f) {
	return f->at;
}

int fclose(N3ds_file* f) {
	const std::unique_ptr<N3ds_file> owner(f);
	return store_file(f->name, std::move(f->data)) ? 0 : EOF;
}

bool n3ds_exists(const char* name) {
	const std::string key = cache_key(name);
	if (const size_t dir = gamedat_dir(key)) {
		return get_gamedat(key.substr(0, dir)).files.count(key.substr(dir)) != 0;
	}
	if (get_listing(key) != nullptr) {
		return !known_missing(key);
	}
	struct stat info;
	return stat(name, &info) == 0;
}

void n3ds_remove(const char* name) {
	const std::string key = cache_key(name);
	if (const size_t dir = gamedat_dir(key)) {
		Gamedat& game = get_gamedat(key.substr(0, dir));
		if (game.files.erase(key.substr(dir)) != 0) {
			game.changed = true;
		}
		return;
	}
	if (key == last_save_name) {
		last_save.reset();
	}
	if (known_missing(key)) {
		return;
	}
	forget(key);
	if (Listing* names = get_listing(key)) {
		names->erase(key.substr(key.rfind('/') + 1));
	}
	std::remove(name);
}

void n3ds_flush_gamedat() {
	for (auto& [dir, game] : gamedats) {
		if (!game.changed) {
			continue;
		}
		// The old file stays until the new one is complete.
		const std::string name     = dir + pack_name;
		const std::string new_name = dir + pack_new;
		if (write_file(new_name.c_str(), pack(game))) {
			std::remove(name.c_str());
			if (std::rename(new_name.c_str(), name.c_str()) != 0) {
				std::cerr << "3DS: cannot rename " << new_name << ": " << std::strerror(errno) << std::endl;
			}
			game.changed = false;
		}
	}
}

std::unique_ptr<std::istream> n3ds_open_in(const char* name, std::ios_base::openmode mode) {
	(void)mode;    // Always binary on the 3DS; there is no text translation.
	const std::string key = cache_key(name);
	if (const size_t dir = gamedat_dir(key)) {
		const Gamedat& game = get_gamedat(key.substr(0, dir));
		const auto     it   = game.files.find(key.substr(dir));
		return it != game.files.end() ? std::make_unique<Memistream>(it->second) : nullptr;
	}
	if (last_save && key == last_save_name) {
		return std::make_unique<Memistream>(last_save);
	}
	if (known_missing(key)) {
		return nullptr;
	}
	if (const auto it = paged_files.find(key); it != paged_files.end()) {
		return std::make_unique<Pagedstream>(it->second);
	}
	if (const auto it = open_files.find(key); it != open_files.end()) {
		if (auto shared = it->second.lock()) {
			return std::make_unique<Memistream>(std::move(shared));
		}
	}
	FILE* f = std::fopen(name, "rb");
	if (f == nullptr) {
		if (errno != ENOENT) {
			std::cerr << "3DS: open failed for " << name << ": " << std::strerror(errno) << " (errno " << errno
					  << "), open handles " << open_handles() << std::endl;
		}
		return nullptr;
	}
	if (std::fseek(f, 0, SEEK_END) != 0) {
		std::fclose(f);
		return nullptr;
	}
	const long size = std::ftell(f);
	if (size < 0) {
		std::fclose(f);
		return nullptr;
	}
	const bool is_flx = key.size() > 4 && key.compare(key.size() - 4, 4, ".flx") == 0;
	if (size > 12L * 1024 * 1024 || (size > 4L * 1024 * 1024 && is_flx)) {
		// Not all of it in memory, of which the original 3DS has none to
		// spare: exult_si.flx has 11 MB, and the sound effects of the audio
		// pack up to 12 MB. It stays open, and there are only a few of these.
		const auto file  = std::make_shared<Paged_file>(f, size);
		paged_files[key] = file;
		return std::make_unique<Pagedstream>(file);
	}
	std::rewind(f);
	const auto contents = std::make_shared<std::vector<char>>(static_cast<size_t>(size));
	auto&      data     = *contents;
	size_t     got      = 0;
	while (got < data.size()) {
		const size_t n = std::fread(data.data() + got, 1, data.size() - got, f);
		if (n == 0) {
			break;
		}
		got += n;
	}
	std::fclose(f);
	if (got != data.size()) {
		std::cerr << "3DS: short read on " << name << " (" << got << " of " << size << ")" << std::endl;
		return nullptr;
	}
	if (is_savegame(key)) {
		last_save_name = key;
		last_save      = contents;
	} else {
		open_files[key] = contents;
		if (contents->size() <= small_file && get_listing(key) != nullptr) {
			small_files[key] = contents;
		}
	}
	return std::make_unique<Memistream>(contents);
}

void n3ds_fs_report(const char* when) {
	const struct mallinfo mi = mallinfo();
	std::cout << "3DS fs (" << when << "): " << open_handles() << " open handles, heap in use " << (mi.uordblks >> 10)
			  << " KB; devices:";
	for (int i = 0; i < STD_MAX; i++) {
		if (devoptab_list[i] != nullptr && devoptab_list[i]->name != nullptr) {
			std::cout << ' ' << devoptab_list[i]->name;
		}
	}
	std::cout << std::endl;
}

#endif    // __3DS__
