// Shared helpers for the ygopro-core fuzz harnesses. Everything goes through the public C API in
// ocgapi.h: the harnesses install in-memory script/card readers, build a duel, and drive process().
//
// State kept across inputs: only the reader/handler function pointers (set identically for every
// input) and the per-input globals below, which each harness overwrites before create_duel(). Every
// duel is destroyed with end_duel() before returning, so no game state survives an input.
#ifndef OCG_FUZZ_COMMON_H_
#define OCG_FUZZ_COMMON_H_

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "card_data.h"
#include "ocgapi.h"

namespace ocgfuzz {

// SIZE_RETURN_VALUE in common.h: set_responseb() always copies this many bytes.
constexpr size_t kResponseSize = SIZE_RETURN_VALUE;

static uint32_t quiet_handler(intptr_t pduel, uint32_t type) {
	char buf[1024];
	get_log_message(pduel, buf);
	if (std::getenv("OCG_FUZZ_VERBOSE"))
		std::fprintf(stderr, "[%u] %s\n", type, buf);
	return 0;
}

// Read every pending message (get_message copies the whole buffer; size it from process()).
static void drain(intptr_t d, uint32_t r, std::vector<uint8_t>& buf) {
	size_t len = r & PROCESSOR_BUFFER_LEN;
	if (buf.size() < len + 16)
		buf.resize(len + 16);
	get_message(d, buf.data());
}

// Exercise the query serialisers the way a client does after each step.
static void query_all(intptr_t d, std::vector<uint8_t>& qbuf, uint32_t flags) {
	static const uint8_t locs[] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40};
	if (qbuf.size() < 0x40000)
		qbuf.resize(0x40000);
	query_field_info(d, qbuf.data());
	for (uint8_t p = 0; p < 2; ++p) {
		for (uint8_t loc : locs) {
			query_field_count(d, p, loc);
			query_field_card(d, p, loc, flags, qbuf.data(), 0);
		}
		for (uint8_t seq = 0; seq < 7; ++seq)
			query_card(d, p, 0x04, seq, flags, qbuf.data(), 0);
	}
}

// Feed a response stream: each response is one length byte n, then n bytes, zero padded to
// SIZE_RETURN_VALUE. The loop is bounded so a duel that never ends still returns.
static void run_responses(intptr_t d, const uint8_t* data, size_t size, int max_steps, uint32_t qflags) {
	std::vector<uint8_t> msg, qbuf;
	size_t pos = 0;
	for (int i = 0; i < max_steps; ++i) {
		uint32_t r = process(d);
		drain(d, r, msg);
		if (r & PROCESSOR_END)
			break;
		if (qflags)
			query_all(d, qbuf, qflags);
		if (r & PROCESSOR_WAITING) {
			if (pos >= size)
				break;
			uint8_t resp[kResponseSize] = {0};
			size_t n = data[pos++];
			if (n > size - pos)
				n = size - pos;
			if (n > kResponseSize)
				n = kResponseSize;
			std::memcpy(resp, data + pos, n);
			pos += n;
			set_responseb(d, resp);
		}
	}
}

}  // namespace ocgfuzz

#endif
