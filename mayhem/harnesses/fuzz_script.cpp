// fuzz_script: the input is a single-mode (puzzle) Lua script, loaded through the public API the
// way YGOPro clients load a puzzle file: preload_script() via the installed script reader, then
// start_duel() and a bounded process() loop. Reaches interpreter.cpp and every script library
// (Debug/Duel/Card/Effect/Group), then field/operations/processor through the duel loop.
#include "ocg_fuzz_common.h"

static const uint8_t* g_data;
static size_t g_size;

// Only the puzzle script exists; constant.lua/utility.lua/procedure.lua and card scripts are
// absent (the interpreter logs an error and carries on, as with a missing file).
static uint8_t* script_reader_fn(const char* name, int* len) {
	if (std::strcmp(name, "fuzz.lua") != 0)
		return nullptr;
	*len = (int)g_size;
	return (uint8_t*)g_data;
}

static uint32_t card_reader_fn(uint32_t code, card_data* d) {
	d->clear();
	d->code = code;
	d->type = (code & 1) ? 0x21 : ((code & 2) ? 0x2 : 0x4);  // effect monster / spell / trap
	d->level = code % 12 + 1;
	d->attribute = 1u << (code % 7);
	d->race = 1u << (code % 25);
	d->attack = (int32_t)(code % 30) * 100;
	d->defense = (int32_t)(code % 25) * 100;
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
	if (size > 0x100000)  // the stock default_script_reader caps scripts at 1 MiB
		return -1;
	g_data = data;
	g_size = size;
	set_script_reader(script_reader_fn);
	set_card_reader(card_reader_fn);
	set_message_handler(ocgfuzz::quiet_handler);
	intptr_t d = create_duel(1);
	set_player_info(d, 0, 8000, 5, 1);
	set_player_info(d, 1, 8000, 5, 1);
	for (uint32_t i = 0; i < 10; i++) {
		new_card(d, 100 + i, 0, 0, 0x01, 0, 0x8);
		new_card(d, 200 + i, 1, 1, 0x01, 0, 0x8);
	}
	preload_script(d, "fuzz.lua");
	start_duel(d, 0);
	std::vector<uint8_t> msg;
	for (int i = 0; i < 64; i++) {
		uint32_t r = process(d);
		ocgfuzz::drain(d, r, msg);
		if (r & PROCESSOR_END)
			break;
		if (r & PROCESSOR_WAITING)
			set_responsei(d, 0);
	}
	end_duel(d);
	return 0;
}
