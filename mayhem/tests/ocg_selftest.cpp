// ocg_selftest: known-answer functional tests for ygopro-core through its public API (upstream
// ships no test suite). Each case loads a Lua script with preload_script(), collects the strings
// it reports through Debug.Message (message type 2), and compares them with the expected values;
// API-level cases check query_field_count()/query_field_info() and the process() message stream.
// Prints "PASS <name>" / "FAIL <name>" lines; mayhem/test.sh counts them.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "card_data.h"
#include "ocgapi.h"

static std::string g_script;
static std::vector<std::string> g_log;

static uint8_t* reader(const char* name, int* len) {
	if (std::strcmp(name, "test.lua") != 0)
		return nullptr;
	*len = (int)g_script.size();
	return (uint8_t*)g_script.data();
}
static uint32_t creader(uint32_t code, card_data* d) {
	d->clear();
	d->code = code;
	d->type = 0x21;
	d->level = 4;
	d->attribute = 0x10;
	d->race = 0x1;
	d->attack = (int32_t)(code % 100) * 10;
	d->defense = 1200;
	return 0;
}
static uint32_t handler(intptr_t d, uint32_t type) {
	char buf[1024];
	get_log_message(d, buf);
	if (type == 2)
		g_log.push_back(buf);
	return 0;
}

static int passed, failed;
static void check(const char* name, bool ok, const std::string& detail = "") {
	if (ok) {
		++passed;
		std::printf("PASS %s\n", name);
	} else {
		++failed;
		std::printf("FAIL %s %s\n", name, detail.c_str());
	}
}

static intptr_t setup() {
	intptr_t d = create_duel(42);
	set_player_info(d, 0, 8000, 5, 1);
	set_player_info(d, 1, 7000, 5, 1);
	for (uint32_t i = 0; i < 10; i++) {
		new_card(d, 100 + i, 0, 0, 0x01, 0, 0x8);
		new_card(d, 200 + i, 1, 1, 0x01, 0, 0x8);
	}
	return d;
}

static void script_case(const char* name, const char* script, const std::vector<std::string>& want) {
	g_log.clear();
	g_script = script;
	intptr_t d = setup();
	int ok = preload_script(d, "test.lua");
	end_duel(d);
	std::string got;
	for (auto& s : g_log)
		got += "[" + s + "]";
	check(name, ok && g_log == want, "got " + got);
}

int main() {
	set_script_reader(reader);
	set_card_reader(creader);
	set_message_handler(handler);

	script_case("debug_message", "Debug.Message('hello') Debug.Message(1+2)", {"hello", "3"});
	script_case("lp_initial", "Debug.Message(Duel.GetLP(0)) Debug.Message(Duel.GetLP(1))", {"8000", "7000"});
	script_case("set_player_info", "Debug.SetPlayerInfo(0,1234,0,0) Debug.Message(Duel.GetLP(0))", {"1234"});
	script_case("check_lp_cost",
		"Debug.Message(tostring(Duel.CheckLPCost(0,1000))) Debug.Message(tostring(Duel.CheckLPCost(0,9000)))",
		{"true", "false"});
	script_case("add_card",
		"local c=Debug.AddCard(123,0,0,0x04,0,1) Debug.Message(c:GetCode()) Debug.Message(c:GetAttack())"
		" Debug.Message(c:GetLevel()) Debug.Message(c:GetLocation())",
		{"123", "230", "4", "4"});
	script_case("deck_count",
		"Debug.Message(Duel.GetFieldGroupCount(0,0x01,0)) Debug.Message(Duel.GetFieldGroupCount(0,0x01,0x01))",
		{"10", "20"});
	script_case("group_ops",
		"local g=Duel.GetFieldGroup(0,0x01,0)"
		" Debug.Message(g:GetCount()) Debug.Message(g:GetSum(Card.GetAttack))"
		" Debug.Message(g:Filter(function(c) return c:GetAttack()>=50 end,nil):GetCount())",
		{"10", "450", "5"});
	script_case("effect_api",
		"local c=Debug.AddCard(321,0,0,0x04,0,1) local e=Effect.CreateEffect(c) e:SetCode(100) e:SetValue(7)"
		" Debug.Message(e:GetCode()) Debug.Message(e:GetValue())",
		{"100", "7"});

	// API level: counts and the duel message stream.
	g_script = "";
	intptr_t d = setup();
	check("query_field_count_deck", query_field_count(d, 0, 0x01) == 10 && query_field_count(d, 1, 0x01) == 10);
	start_duel(d, 0);
	std::vector<uint8_t> buf(0x40000);
	int32_t info = query_field_info(d, buf.data());
	int32_t lp0;
	std::memcpy(&lp0, buf.data() + 2, 4);  // MSG_RELOAD_FIELD, duel_rule, then player 0's LP
	check("query_field_info_lp0", info > 7 && lp0 == 8000, "lp0=" + std::to_string(lp0));
	uint32_t r = process(d);
	int32_t len = get_message(d, buf.data());
	check("process_messages", len > 0 && (uint32_t)len == (r & 0x0fffffff), "len=" + std::to_string(len));
	check("query_field_count_hand", query_field_count(d, 0, 0x02) == 5 && query_field_count(d, 0, 0x01) == 5,
		"hand=" + std::to_string(query_field_count(d, 0, 0x02)));
	end_duel(d);

	std::printf("passed=%d failed=%d\n", passed, failed);
	return failed ? 1 : 0;
}
