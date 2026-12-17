// Lines out (ASCII, exact text) and lines in (ORC's own examples from
// daw-bridge-protocol.md section 5).
#include "Check.h"
#include "core/Json.h"
#include "core/Protocol.h"

#include <juce_core/juce_core.h>

using namespace orclink;
using namespace orclink::test;

namespace {
bool ascii(const std::string& s)
{
    for (const char c : s)
        if (static_cast<unsigned char>(c) > 0x7F) return false;
    return true;
}
} // namespace

int main()
{
    // ── jsonString ──
    same(jsonString("Vox"), "\"Vox\"", "plain text");
    same(jsonString("a\"b\\c"), "\"a\\\"b\\\\c\"", "quote and backslash escaped");
    same(jsonString("a\nb\tc\x01"), "\"a\\nb\\tc\\u0001\"", "control characters escaped");
    same(jsonString("St\xC3\xB6rsender"), "\"St\\u00F6rsender\"", "ö as \\u00F6");
    same(jsonString("\xE2\x82\xAC"), "\"\\u20AC\"", "€ as \\u20AC");
    same(jsonString("\xF0\x9F\x8E\xB8"), "\"\\uD83C\\uDFB8\"", "an emoji as a surrogate pair");
    same(jsonString("x\xFFy"), "\"x\\uFFFDy\"", "broken UTF-8 becomes U+FFFD");
    check(ascii(jsonString("Gr\xC3\xBCn \xE6\x97\xA5\xE6\x9C\xAC")), "output is ASCII only");

    // What we write, JUCE reads back as the same text.
    {
        const std::string s = "Bass \xC3\xA4\xE2\x82\xAC\xF0\x9F\x8E\xB8 \"q\"";
        juce::var v;
        const bool parsed = juce::JSON::parse(juce::String("{\"t\":") + jsonString(s) + "}", v).wasOk();
        check(parsed && v.getProperty("t", {}).toString().toStdString() == s, "round trip through a JSON reader");
    }

    same(Line().str("ev", "x").integer("n", -3).flag("b", true).num("v", 0.5).text(),
          "{\"ev\":\"x\",\"n\":-3,\"b\":true,\"v\":0.5}", "Line builds one object");
    same(rgbHex(0xFFFF8000u), "FF8000", "rgbHex drops alpha");
    same(rgbHex(0x00000A0Bu), "000A0B", "rgbHex pads");

    // ── lines out ──
    same(helloLine({ "Studio Pro", "0.1.0", 4711, "Studio Pro:4711" }),
          "{\"ev\":\"hello\",\"proto\":1,\"daw\":\"Studio Pro\",\"ver\":\"0.1.0\",\"owns\":[\"strip\"],"
          "\"host\":\"Studio Pro\",\"pid\":4711,\"group\":\"Studio Pro:4711\",\"join\":\"auto\",\"client\":\"orc-link\"}",
          "hello: owns strip only, plan 4.1 fields");
    same(instLine({ Part::cs, "ab12cd34.1", "Vox", "", 0xFFFF8000u, std::nullopt }),
          "{\"ev\":\"inst\",\"part\":\"cs\",\"id\":\"ab12cd34.1\",\"track\":\"Vox\",\"plugin\":\"\",\"rgb\":\"FF8000\"}",
          "inst with colour, no order");
    same(instLine({ Part::bc, "x.2", "", "Comp", std::nullopt, 12 }),
          "{\"ev\":\"inst\",\"part\":\"bc\",\"id\":\"x.2\",\"track\":\"\",\"plugin\":\"Comp\",\"order\":12}",
          "inst with order, no colour");
    same(instGoneLine(Part::cs, "x.1"), "{\"ev\":\"inst\",\"part\":\"cs\",\"id\":\"x.1\",\"gone\":true}", "inst gone");
    same(stripLine({ Part::cs, "Vox", "No plug-in", 0xFFFF8000u, 3, false }),
          "{\"ev\":\"strip\",\"part\":\"cs\",\"track\":\"Vox\",\"plugin\":\"No plug-in\",\"rgb\":\"FF8000\",\"n\":3,\"bypass\":false}",
          "strip as section 4 of the protocol has it");
    same(stripLine({ Part::bc, "Bus", "", std::nullopt, 1, true }),
          "{\"ev\":\"strip\",\"part\":\"bc\",\"track\":\"Bus\",\"plugin\":\"\",\"rgb\":\"\",\"n\":1,\"bypass\":true}",
          "strip without colour sends rgb empty");
    same(stripNoneLine(Part::bc), "{\"ev\":\"strip\",\"part\":\"bc\",\"none\":true}", "strip none");

    // ── lines in: the protocol doc's own examples ──
    using K = Incoming::Kind;
    {
        const Incoming in = parseLine("{\"ev\":\"hello\",\"app\":\"ORC\",\"proto\":1,\"slot\":2,\"first\":0,\"count\":8}");
        check(in.kind == K::Hello && in.slot == 2, "ORC's hello: slot 2");
    }
    {
        const Incoming in = parseLine("{\"ev\":\"sturn\",\"part\":\"cs\",\"role\":\"hfGain\",\"n\":2,\"fine\":false}");
        check(in.kind == K::Sturn && in.part == Part::cs && in.role == "hfGain" && in.delta == 2 && !in.fine, "sturn");
    }
    {
        const Incoming in = parseLine("{\"ev\":\"sturn\",\"part\":\"bc\",\"role\":\"bcRatio\",\"n\":-1,\"fine\":true}");
        check(in.kind == K::Sturn && in.part == Part::bc && in.delta == -1 && in.fine, "sturn fine, negative");
    }
    {
        const Incoming in = parseLine("{\"ev\":\"spress\",\"part\":\"cs\",\"role\":\"eqIn\",\"down\":true}");
        check(in.kind == K::Spress && in.role == "eqIn" && in.down, "spress");
    }
    {
        const Incoming in = parseLine("{\"ev\":\"spick\",\"part\":\"cs\",\"d\":1}");
        check(in.kind == K::Spick && in.part == Part::cs && in.delta == 1, "spick");
    }
    {
        const Incoming in = parseLine("{\"ev\":\"ssel\",\"part\":\"bc\",\"id\":\"h1.7\"}");
        check(in.kind == K::Ssel && in.part == Part::bc && in.id == "h1.7", "ssel (plan 4.2)");
    }
    {
        const Incoming in = parseLine("{\"ev\":\"error\",\"msg\":\"all three DAW slots are taken\"}");
        check(in.kind == K::Error && in.msg == "all three DAW slots are taken", "error with its text");
    }
    {
        const Incoming in = parseLine("{\"ev\":\"error\",\"msg\":\"Gr\\u00fcn\"}");
        check(in.msg == "Gr\xC3\xBCn", "\\u escapes from ORC read as UTF-8");
    }
    check(parseLine("{\"ev\":\"pong\"}").kind == K::Pong, "pong");
    check(parseLine("{\"ev\":\"window\",\"first\":8,\"count\":8}").kind == K::Other, "a line ORC Link does not use");
    check(parseLine("not json").kind == K::Invalid, "not JSON");
    check(parseLine("[1,2]").kind == K::Invalid, "not an object");
    check(!parseLine("{\"ev\":\"spick\",\"part\":\"xx\",\"d\":1}").part, "unknown part");

    return finish();
}
