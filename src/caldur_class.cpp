// src/caldur_class.cpp
// calendarDuration class, constructors, unit helpers, and operators.

#include "time_internal.hpp"
#include <numkit/value/object.hpp>
#include <numkit/value/string_ops.hpp>
#include <numkit/value/coercions.hpp>

namespace numkit::time {

namespace detail {

Value constructCalDurFromUnit(const Value &x, keel::i64 monthMult, keel::i64 dayMult,
                              keel::StringRef fnName, keel::Allocator *mr)
{
    if (x.isObject() && objects::classNameRef(x) == "calendarDuration") {
        const keel::usize n = objects::count(x);
        auto extract = [&](const CalDurElemPayload *p) -> keel::f64 {
            if (!p)
                return 0.0;
            if (monthMult != 0)
                return keel::as<keel::f64>(p->months) / keel::as<keel::f64>(monthMult);
            return keel::as<keel::f64>(p->days) / keel::as<keel::f64>(dayMult);
        };
        if (n == 1u)
            return Value::scalar(extract(calElem(x, 0u)), mr);
        Value out = x.dims().isEmpty()
                        ? Value::forDims(x.dims(), ValueType::DOUBLE, mr)
                        : Value::forDimsUninit(x.dims(), ValueType::DOUBLE, mr);
        keel::f64 *dst = out.dataMut<keel::f64>();
        for (keel::usize i = 0u; i < n; ++i)
            dst[i] = extract(calElem(x, i));
        return out;
    }
    if (!x.isNumeric() && !x.isLogical())
        throw Error(
            keel::format("numkit:{}:InvalidInput: Expected a numeric integer array.", fnName).c_str(),
            0, 0, fnName, "", keel::format_small<96>("numkit:{}:InvalidInput", fnName));
    const keel::usize n = x.numel();
    keel::Array<CalDurElemPayload> items(mr);
    items.resize(n);
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const keel::ArrayRef<keel::f64> xv = coerce::viewDouble(x, scratch);
    for (keel::usize i = 0u; i < n; ++i) {
        const keel::f64 v = xv[i];
        if (!keel::is_finite(v) || keel::floor(v) != v)
            throw Error(
                keel::format("numkit:{}:MustBeInteger: Calendar duration quantities must be finite integers.", fnName).c_str(),
                0, 0, fnName, "", keel::format_small<96>("numkit:{}:MustBeInteger", fnName));
        const keel::i64 iv = keel::as<keel::i64>(v);
        items[i] = CalDurElemPayload(iv * monthMult, iv * dayMult, 0.0);
    }
    return makeCalDurArray(x.dims(), items.as_ref(), mr);
}

namespace {

ObjectMethod makeCalAddSubOp(keel::i64 sign)
{
    return [sign](Value &, keel::ArrayRef<Value> args, keel::usize, keel::MutArrayRef<Value> outs, CallContext &ctx) {
        auto *mr = allocOf(ctx);
        const Value &lhs = args[0];
        const Value &rhs = args[1];
        if (sign > 0 && lhs.isObject() && objects::classNameRef(lhs) == "calendarDuration"
            && rhs.isObject() && objects::classNameRef(rhs) == "datetime") {
            const Dims d = broadcastDims(lhs, rhs, "plus");
            const keel::usize n = d.numel();
            keel::Array<keel::f64> sds(mr);
            sds.resize(n);
            const auto *p0 = dtElem(rhs, 0u);
            for (keel::usize i = 0u; i < n; ++i) {
                const auto *cp = calElem(lhs, objects::count(lhs) == 1u ? 0u : i);
                const auto *dp = dtElem(rhs, objects::count(rhs) == 1u ? 0u : i);
                sds[i] = addCalendarMonths(dp->serialDay, cp->months, cp->days, cp->seconds);
            }
            outs[0] = makeDatetimeArray(d, sds.as_ref(),
                                        p0 ? p0->format.as_ref() : keel::StringRef(""),
                                        p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
            return;
        }
        if (!lhs.isObject() || objects::classNameRef(lhs) != "calendarDuration"
            || !rhs.isObject() || objects::classNameRef(rhs) != "calendarDuration")
            throw Error("numkit:calendarDuration:TypeMismatch: Both operands must be calendarDurations.");
        const Dims d = broadcastDims(lhs, rhs, sign > 0 ? "plus" : "minus");
        const keel::usize n = d.numel();
        keel::Array<CalDurElemPayload> items(mr);
        items.resize(n);
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *c1 = calElem(lhs, objects::count(lhs) == 1u ? 0u : i);
            const auto *c2 = calElem(rhs, objects::count(rhs) == 1u ? 0u : i);
            items[i] = CalDurElemPayload(
                c1->months + sign * c2->months,
                c1->days + sign * c2->days,
                c1->seconds + keel::as<keel::f64>(sign) * c2->seconds);
        }
        outs[0] = makeCalDurArray(d, items.as_ref(), mr);
    };
}

ObjectMethod makeCalEqOp(bool neg)
{
    return [neg](Value &, keel::ArrayRef<Value> args, keel::usize, keel::MutArrayRef<Value> outs, CallContext &ctx) {
        auto *mr = allocOf(ctx);
        const Value &lhs = args[0];
        const Value &rhs = args[1];
        if (!lhs.isObject() || !rhs.isObject()
            || objects::classNameRef(lhs) != "calendarDuration"
            || objects::classNameRef(rhs) != "calendarDuration") {
            outs[0] = Value::logicalScalar(neg, mr);
            return;
        }
        const Dims d = broadcastDims(lhs, rhs, neg ? "ne" : "eq");
        const keel::usize n = d.numel();
        auto eq1 = [neg](const CalDurElemPayload *a, const CalDurElemPayload *b) -> bool {
            const bool e = a && b && a->months == b->months && a->days == b->days
                           && keel::abs(a->seconds - b->seconds) <= 1e-9;
            return neg ? !e : e;
        };
        if (n == 1u) {
            outs[0] = Value::logicalScalar(eq1(calElem(lhs, 0u), calElem(rhs, 0u)), mr);
            return;
        }
        Value out = d.isEmpty()
                        ? Value::forDims(d, ValueType::LOGICAL, mr)
                        : Value::forDimsUninit(d, ValueType::LOGICAL, mr);
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *c1 = calElem(lhs, objects::count(lhs) == 1u ? 0u : i);
            const auto *c2 = calElem(rhs, objects::count(rhs) == 1u ? 0u : i);
            out.logicalSpanMut().data()[i] = eq1(c1, c2) ? 1u : 0u;
        }
        outs[0] = keel::move(out);
    };
}

} // namespace

void registerCalDurClass(PluginContext &ctx)
{
    keel::Allocator *clsAlloc = ctx.allocator() ? ctx.allocator() : keel::default_allocator();
    BuiltinClass cal;
    cal.name = keel::String("calendarDuration", clsAlloc);
    cal.isHandle = false;
    cal.propNames.push_back(keel::String("Format", clsAlloc));

    cal.construct = [](keel::ArrayRef<Value> args, CallContext &c) -> Value {
        return calendarDuration(args, allocOf(c));
    };
    auto addCalMethod = [&](keel::StringRef mname, keel::i64 mm, keel::i64 dm) {
        cal.methods.put(keel::String(mname, clsAlloc),
                        [mm, dm, mname](Value &self, keel::ArrayRef<Value>, keel::usize,
                                        keel::MutArrayRef<Value> outs, CallContext &c) {
            outs[0] = constructCalDurFromUnit(self, mm, dm, mname, allocOf(c));
        });
    };
    addCalMethod("calyears", 12, 0);
    addCalMethod("calquarters", 3, 0);
    addCalMethod("calmonths", 1, 0);
    addCalMethod("calweeks", 0, 7);
    addCalMethod("caldays", 0, 1);

    cal.methods.put(keel::String("char", clsAlloc),
                    [](Value &self, keel::ArrayRef<Value>, keel::usize, keel::MutArrayRef<Value> outs, CallContext &c) {
        const auto *p = calElem(self, 0u);
        outs[0] = Value::fromString(p ? formatCalDurElem(*p) : keel::String::from("0d"), allocOf(c));
    });
    cal.methods.put(keel::String("string", clsAlloc),
                    [](Value &self, keel::ArrayRef<Value>, keel::usize, keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = objects::count(self);
        Value s = strings::array(self.dims().rows(), self.dims().cols(), mr);
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *p = calElem(self, i);
            strings::elemSet(s, i, p ? formatCalDurElem(*p) : keel::String::from("0d"));
        }
        outs[0] = keel::move(s);
    });
    cal.ops.put(keel::String("uminus", clsAlloc),
                [](Value &self, keel::ArrayRef<Value>, keel::usize, keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = objects::count(self);
        keel::Array<CalDurElemPayload> items(mr);
        items.resize(n);
        for (keel::usize i = 0u; i < n; ++i) {
            if (const auto *p = calElem(self, i))
                items[i] = CalDurElemPayload(-p->months, -p->days, -p->seconds);
        }
        outs[0] = makeCalDurArray(self.dims(), items.as_ref(), mr);
    });
    cal.ops.put(keel::String("uplus", clsAlloc),
                [](Value &self, keel::ArrayRef<Value>, keel::usize, keel::MutArrayRef<Value> outs, CallContext &) {
        outs[0] = self;
    });
    cal.ops.put(keel::String("plus", clsAlloc), makeCalAddSubOp(+1));
    cal.ops.put(keel::String("minus", clsAlloc), makeCalAddSubOp(-1));
    cal.ops.put(keel::String("eq", clsAlloc), makeCalEqOp(false));
    cal.ops.put(keel::String("ne", clsAlloc), makeCalEqOp(true));
    cal.dispText = [](const Value &self) -> keel::String {
        const keel::usize R = self.dims().rows(), C = self.dims().cols();
        keel::String os;
        if (R * C == 0u) {
            keel::format_into(os, "  {}\xC3\x97{} empty calendarDuration array\n", R, C);
            return os;
        }
        if (R * C > 1u) keel::format_into(os, "  {}\xC3\x97{} calendarDuration array\n\n", R, C);
        else os.append("  calendarDuration\n\n");
        for (keel::usize r = 0u; r < R; ++r) {
            os.append("   ");
            for (keel::usize c = 0u; c < C; ++c) {
                const auto *p = calElem(self, c * R + r);
                os.push_back(' ');
                os.append(p ? formatCalDurElem(*p).as_ref() : keel::StringRef("0d"));
                if (c + 1u < C) os.append("   ");
            }
            os.push_back('\n');
        }
        return os;
    };
    ctx.registerClass(keel::move(cal));
}

} // namespace detail

Value calendarDuration(keel::ArrayRef<Value> args, keel::Allocator *mr)
{
    if (args.empty()) {
        const detail::CalDurElemPayload zero(0, 0, 0.0);
        return detail::makeCalDurArray(Dims(1u, 1u), keel::ArrayRef<detail::CalDurElemPayload>(&zero, 1u), mr);
    }
    if (args.size() == 1u && args[0].isNumeric() && args[0].dims().cols() == 3u) {
        const keel::usize R = args[0].dims().rows();
        keel::Array<detail::CalDurElemPayload> items(mr);
        items.resize(R);
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        const keel::ArrayRef<keel::f64> av = coerce::viewDouble(args[0], scratch);
        for (keel::usize r = 0u; r < R; ++r) {
            const keel::i64 y = keel::round_i64(av[r]);
            const keel::i64 m = keel::round_i64(av[r + R]);
            const keel::i64 d = keel::round_i64(av[r + 2u * R]);
            items[r] = detail::CalDurElemPayload(y * 12 + m, d, 0.0);
        }
        return detail::makeCalDurArray(Dims(R, 1u), items.as_ref(), mr);
    }
    if (args.size() == 3u || args.size() == 6u) {
        const Dims d = detail::resolveBroadcastDims(args, args.size(), "calendarDuration");
        const keel::usize n = d.numel();
        keel::Array<detail::CalDurElemPayload> items(mr);
        items.resize(n);
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        keel::ArrayRef<keel::f64> argViews[6];
        keel::f64 argScalars[6] = {};
        bool argIsScalar[6] = {};
        for (keel::usize k = 0u; k < args.size(); ++k) {
            if (args[k].numel() == 1u) {
                argIsScalar[k] = true;
                argScalars[k] = args[k].toScalar();
            } else {
                argViews[k] = coerce::viewDouble(args[k], scratch);
            }
        }
        auto elem = [&](keel::usize k, keel::usize i) -> keel::f64 {
            return argIsScalar[k] ? argScalars[k] : argViews[k][i];
        };
        for (keel::usize i = 0u; i < n; ++i) {
            const keel::i64 y = keel::round_i64(elem(0u, i));
            const keel::i64 m = keel::round_i64(elem(1u, i));
            const keel::i64 dy = keel::round_i64(elem(2u, i));
            keel::f64 sec = 0.0;
            if (args.size() == 6u)
                sec = elem(3u, i) * 3600.0 + elem(4u, i) * 60.0 + elem(5u, i);
            items[i] = detail::CalDurElemPayload(y * 12 + m, dy, sec);
        }
        return detail::makeCalDurArray(d, items.as_ref(), mr);
    }
    throw Error("numkit:calendarDuration:InvalidArgs: Expected calendarDuration(Y, M, D) or calendarDuration(Y, M, D, H, MI, S).");
}

Value caldays(const Value &x, keel::Allocator *mr) { return detail::constructCalDurFromUnit(x, 0, 1, "caldays", mr); }
Value calweeks(const Value &x, keel::Allocator *mr) { return detail::constructCalDurFromUnit(x, 0, 7, "calweeks", mr); }
Value calmonths(const Value &x, keel::Allocator *mr) { return detail::constructCalDurFromUnit(x, 1, 0, "calmonths", mr); }
Value calquarters(const Value &x, keel::Allocator *mr) { return detail::constructCalDurFromUnit(x, 3, 0, "calquarters", mr); }
Value calyears(const Value &x, keel::Allocator *mr) { return detail::constructCalDurFromUnit(x, 12, 0, "calyears", mr); }

Value iscalendarduration(const Value &x, keel::Allocator *mr)
{
    return Value::logicalScalar(x.isObject() && objects::classNameRef(x) == "calendarDuration", mr);
}

} // namespace numkit::time
