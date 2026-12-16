// fuzz_card_script: the input is a card script followed by a response stream. The bytes before
// the first NUL are served by the script reader as every card's ./script/c<code>.lua (the core
// sets self_table/self_code and calls initial_effect for each card), so effects registered by the
// script take part in a real duel; the bytes after the NUL are the player responses, fed as in
// fuzz_responses. Reaches load_card_script/call_card_function, effect.cpp, coroutine handling and
// chain resolution in processor.cpp.
#include "ocg_fuzz_common.h"

static const uint8_t* g_script;
static size_t g_script_size;

static uint8_t* script_reader_fn(const char* name, int* len) {
	if (std::strncmp(name, "./script/c", 10) != 0)
		return nullptr;
	*len = (int)g_script_size;
	return (uint8_t*)g_script;
}

static uint32_t card_reader_fn(uint32_t code, card_data* d) {
	static const uint32_t types[] = {0x21, 0x11, 0x2, 0x4, 0x10002, 0x20004, 0x41, 0x2021};
	d->clear();
	d->code = code;
	d->type = types[code % 8];
	d->level = code % 12 + 1;
	d->attribute = 1u << (code % 7);
	d->race = 1u << (code % 25);
	d->attack = (int32_t)(code % 30) * 100;
	d->defense = (int32_t)(code % 25) * 100;
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
	const uint8_t* nul = (const uint8_t*)std::memchr(data, 0, size);
	size_t script_len = nul ? (size_t)(nul - data) : size;
	if (script_len > 0x100000)  // the stock default_script_reader caps scripts at 1 MiB
		return -1;
	g_script = data;
	g_script_size = script_len;
	const uint8_t* stream = nul ? nul + 1 : data + size;
	size_t stream_len = (size_t)(data + size - stream);

	set_script_reader(script_reader_fn);
	set_card_reader(card_reader_fn);
	set_message_handler(ocgfuzz::quiet_handler);
	intptr_t d = create_duel(7);
	set_player_info(d, 0, 8000, 5, 1);
	set_player_info(d, 1, 8000, 5, 1);
	for (uint32_t i = 0; i < 12; i++) {
		new_card(d, 100 + i, 0, 0, 0x01, 0, 0x8);
		new_card(d, 200 + i, 1, 1, 0x01, 0, 0x8);
	}
	new_card(d, 300, 0, 0, 0x40, 0, 0x8);
	new_card(d, 301, 1, 1, 0x40, 0, 0x8);
	start_duel(d, 0);
	ocgfuzz::run_responses(d, stream, stream_len, 256, 0x3fffff);
	end_duel(d);
	return 0;
}
