// fuzz_responses: the input is a duel setup plus a stream of player responses, i.e. what a duel
// server receives from untrusted clients. Setup header (FuzzedDataProvider, from the END of the
// input): duel options/rule, LP, hand/draw counts, deck sizes, and 8 card definitions served by
// the card reader. The front of the input is the response stream fed through set_responseb()
// after every process() that returns PROCESSOR_WAITING (playerop.cpp validates them), with the
// query_* serialisers called on every step.
#include <fuzzer/FuzzedDataProvider.h>

#include "ocg_fuzz_common.h"

static card_data g_cards[8];

static uint32_t card_reader_fn(uint32_t code, card_data* d) {
	d->clear();
	if (code >= 1000 && code < 1008)
		*d = g_cards[code - 1000];
	d->code = code;
	return 0;
}

static uint8_t* script_reader_fn(const char*, int*) {
	return nullptr;  // no scripts: the core runs with plain cards only
}

static const uint32_t kTypes[] = {
	0x11, 0x21, 0x2, 0x4, 0x10002, 0x20004, 0x41, 0x81, 0x2021, 0x800021, 0x1000021, 0x4000021, 0x4011, 0x80002,
};

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
	FuzzedDataProvider fdp(data, size);
	uint32_t options = fdp.ConsumeIntegral<uint32_t>();
	int32_t lp = fdp.ConsumeIntegralInRange<int32_t>(1, 16000);
	int32_t start = fdp.ConsumeIntegralInRange<int32_t>(0, 7);
	int32_t draw = fdp.ConsumeIntegralInRange<int32_t>(0, 3);
	int ndeck = fdp.ConsumeIntegralInRange<int>(0, 40);
	int nextra = fdp.ConsumeIntegralInRange<int>(0, 15);
	for (auto& c : g_cards) {
		c.clear();
		c.type = fdp.PickValueInArray(kTypes);
		c.level = fdp.ConsumeIntegralInRange<uint32_t>(0, 13);
		c.attribute = 1u << fdp.ConsumeIntegralInRange<int>(0, 6);
		c.race = 1u << fdp.ConsumeIntegralInRange<int>(0, 25);
		c.attack = fdp.ConsumeIntegralInRange<int32_t>(-2, 5000);
		c.defense = fdp.ConsumeIntegralInRange<int32_t>(-2, 5000);
		c.lscale = c.rscale = fdp.ConsumeIntegralInRange<uint32_t>(0, 13);
		c.link_marker = fdp.ConsumeIntegral<uint16_t>() & 0x1ef;
		c.setcode[0] = fdp.ConsumeIntegral<uint16_t>();
	}
	uint8_t picks = fdp.ConsumeIntegral<uint8_t>();
	std::vector<uint8_t> stream = fdp.ConsumeRemainingBytes<uint8_t>();

	set_script_reader(script_reader_fn);
	set_card_reader(card_reader_fn);
	set_message_handler(ocgfuzz::quiet_handler);
	intptr_t d = create_duel(options ^ 0x5eed);
	set_player_info(d, 0, lp, start, draw);
	set_player_info(d, 1, lp, start, draw);
	for (uint8_t p = 0; p < 2; ++p) {
		for (int i = 0; i < ndeck; ++i)
			new_card(d, 1000 + ((i + picks + p) % 8), p, p, 0x01, 0, 0x8);
		for (int i = 0; i < nextra; ++i)
			new_card(d, 1000 + ((i * 3 + picks) % 8), p, p, 0x40, 0, 0x8);
	}
	start_duel(d, options);
	ocgfuzz::run_responses(d, stream.data(), stream.size(), 256, 0x3fffff);
	end_duel(d);
	return 0;
}
