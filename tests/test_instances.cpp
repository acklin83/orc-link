// The hub's own instance list.
#include "Check.h"
#include "core/Instances.h"

using namespace orclink;
using namespace orclink::test;

int main()
{
    Instances in("tok");
    const std::string a = in.add(Part::cs).id;
    const std::string b = in.add(Part::bc).id;
    const std::string c = in.add(Part::cs).id;
    const std::string d = in.add(Part::cs).id;

    same(a, "tok.1", "ids: token and counter");
    check(a != b && b != c && c != d, "ids differ");
    check(in.numberOf(a) == 1 && in.numberOf(c) == 2 && in.numberOf(d) == 3, "numbers count within the part");
    check(in.numberOf(b) == 1, "the bus part counts on its own");
    check(in.numberOf("nope") == 0, "unknown id: 0");

    same(in.first(Part::cs), a, "first of cs");
    same(in.first(Part::bc), b, "first of bc");
    same(in.step(Part::cs, a, 1), c, "step +1 skips the other part");
    same(in.step(Part::cs, c, 5), d, "step clamps at the end");
    same(in.step(Part::cs, c, -5), a, "step clamps at the start");
    same(in.step(Part::cs, "other-hub.3", 1), a, "step from someone else's id: the first");
    same(in.step(Part::cs, d, 1, true), a, "round: past the end to the first");
    same(in.step(Part::cs, a, -1, true), d, "round: before the first to the last");
    same(in.step(Part::bc, b, 1, true), b, "round with one: itself");

    in.select(Part::cs, c);
    same(in.selected(Part::cs), c, "selected");
    check(in.remove(c), "remove");
    check(in.selected(Part::cs).empty(), "removing the selected one clears the selection");
    check(in.numberOf(d) == 2, "numbers close up");
    check(!in.remove(c), "remove twice: false");

    const std::string e = in.add(Part::cs).id;
    check(e != c && e != a && e != d, "ids are not reused");

    Instances empty("x");
    check(empty.first(Part::cs).empty(), "empty part: no first");

    in.find(a)->track = "Vox";
    same(in.find(a)->track, "Vox", "find gives the instance to change");
    return finish();
}
