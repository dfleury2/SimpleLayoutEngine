// Unit tests of action.hpp: lambda signatures, parameter types, converted call, and Engine::on with the
// checks on loading.
#include <sle/action.hpp>
#include <sle/engine.hpp>

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
void free_function(int, bool)
{
}

// --------------------------------------------------------------------------
struct Functor
{
    double* out;
    void operator()(double v) const { *out = v; }
};

// --------------------------------------------------------------------------
std::string errors(const Engine& engine)
{
    std::string s;
    for (const auto& d : engine.diagnostics())
        s += d.to_string() + "\n";
    return s;
}

}   // namespace

TEST_SUITE("action")
{
    // ----------------------------------------------------------------------
    TEST_CASE("param_type_name")
    {
        CHECK_EQ(param_type_name(ParamType::Bool), "boolean");
        CHECK_EQ(param_type_name(ParamType::Integer), "integer");
        CHECK_EQ(param_type_name(ParamType::Real), "number");
        CHECK_EQ(param_type_name(ParamType::String), "string");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("make_action: types deduced from the signature")
    {
        using P = std::vector<ParamType>;
        CHECK(make_action([] {}).params.empty());
        CHECK_EQ(make_action([](bool) {}).params, P{ParamType::Bool});
        CHECK_EQ(make_action([](int, long long, unsigned short) {}).params,
                 (P{ParamType::Integer, ParamType::Integer, ParamType::Integer}));
        CHECK_EQ(make_action([](float, double) {}).params, (P{ParamType::Real, ParamType::Real}));
        CHECK_EQ(make_action([](std::string, const std::string&) {}).params, (P{ParamType::String, ParamType::String}));
        CHECK_EQ(make_action([](const int&) noexcept {}).params, P{ParamType::Integer});
        CHECK_EQ(make_action(free_function).params, (P{ParamType::Integer, ParamType::Bool}));
        CHECK_EQ(make_action(&free_function).params, (P{ParamType::Integer, ParamType::Bool}));
        double out = 0;
        CHECK_EQ(make_action(Functor{&out}).params, P{ParamType::Real});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("make_action: bounds of integer parameters")
    {
        const auto spec = make_action([](unsigned char, short, std::int64_t, std::uint64_t, double) {});
        CHECK_EQ(spec.range(0), (IntRange{0, 255}));
        CHECK_EQ(spec.range(1), (IntRange{-32768, 32767}));
        CHECK_EQ(spec.range(2), IntRange{});
        CHECK_EQ(spec.range(3), (IntRange{0, std::numeric_limits<std::int64_t>::max()}));
        CHECK_EQ(spec.range(4), IntRange{});
        CHECK_EQ(spec.range(9), IntRange{});   // beyond: unlimited
        CHECK(IntRange{0, 255}.contains(255));
        CHECK_FALSE(IntRange{0, 255}.contains(256));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("make_action: call with converted arguments")
    {
        int i = 0;
        float f = 0;
        std::string s;
        std::string view;
        bool b = false;
        const ActionSpec spec = make_action([&](int a, float c, const std::string& d, const std::string& e, bool g) {
            i = a;
            f = c;
            s = d;
            view = std::string(e);
            b = g;
        });
        const std::vector<ActionArg> args = {std::int64_t(7), 0.25, std::string("name"), std::string("view"), true};
        spec.invoke(args);
        CHECK_EQ(i, 7);
        CHECK_EQ(f, doctest::Approx(0.25));
        CHECK_EQ(s, "name");
        CHECK_EQ(view, "view");
        CHECK(b);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("make_action: mutable lambda and functor, return value ignored")
    {
        int count = 0;
        const ActionSpec counter = make_action([&count, n = 0]() mutable {
            count = ++n;
            return n;
        });
        counter.invoke({});
        counter.invoke({});
        CHECK_EQ(count, 2);

        double out = 0;
        const std::vector<ActionArg> args = {1.5};
        make_action(Functor{&out}).invoke(args);
        CHECK_EQ(out, 1.5);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Engine::on: count and types checked at load time")
    {
        Engine engine;
        engine.on("select", [](int) {});
        engine.on("rename", [](const std::string&) {});
        CHECK_MESSAGE(engine.load_text(R"(Row #main { Button { on click: select(1); } Button { on click: rename("a"); } })", "ok.layout"),
                      errors(engine));

        CHECK_FALSE(engine.load_text("Row #main { Button { on click: select(); } }", "arity.layout"));
        CHECK_NE(errors(engine).find("action select: 1 argument(s) expected, 0 given"), std::string::npos);

        CHECK_FALSE(engine.load_text(R"(Row #main { Button { on click: select("x"); } })", "type.layout"));
        CHECK_NE(errors(engine).find("action select: argument 1: expected integer, given string"), std::string::npos);
    }
}
