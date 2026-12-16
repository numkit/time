// src/duration_class.cpp
// duration class, constructors, unit helpers, and operators.

#include "time_internal.hpp"
#include <numkit/value/object.hpp>
#include <numkit/value/cell_ops.hpp>
#include <numkit/value/string_ops.hpp>
#include <numkit/value/coercions.hpp>

namespace numkit::time {

namespace detail {

Value constructDurationFromUnit(const Value &x, keel::f64 scaleSeconds,
                                keel::StringRef defaultFmt, keel::StringRef fnName,
                                keel::Allocator *mr)
{
    if (x.isObject() && objects::classNameRef(x) == "duration") {
        const keel::usize n = objects::count(x);
        if (n == 1u) {
            const auto *p = durElem(x, 0u);
            return Value::scalar((p ? p->seconds : 0.0) / scaleSeconds, mr);
        }
        Value out = x.dims().isEmpty()
                        ? Value::forDims(x.dims(), ValueType::DOUBLE, mr)
                        : Value::forDimsUninit(x.dims(), ValueType::DOUBLE, mr);
        keel::f64 *dst = out.dataMut<keel::f64>();
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *p = durElem(x, i);
            dst[i] = (p ? p->seconds : 0.0) / scaleSeconds;
        }
        return out;
    }
    if (!x.isNumeric() && !x.isLogical())
        throw Error(
            keel::format("numkit:{}:InvalidInput: Expected a numeric or duration input.", fnName).c_str(),
            0, 0, fnName, "", keel::format_small<96>("numkit:{}:InvalidInput", fnName));
    const keel::usize n = x.numel();
    keel::Array<keel::f64> secs(mr);
    secs.resize_uninit(n);
    coerce::copyAsDouble(x, secs.data());
    for (keel::usize i = 0u; i < n; ++i)
        secs[i] *= scaleSeconds;
    return makeDurationArray(x.dims(), secs.as_ref(), defaultFmt, mr);
}

namespace {

void addDurUnitMethod(BuiltinClass &dur, keel::Allocator *clsAlloc, keel::StringRef mname, keel::f64 scale)
{
    dur.methods.put(keel::String(mname, clsAlloc),
                    [scale, mname](Value &self, keel::ArrayRef<Value>, keel::usize,
                                   keel::MutArrayRef<Value> outs, CallContext &ctx) {
        outs[0] = constructDurationFromUnit(self, scale, "s", mname, allocOf(ctx));
    });
}

void addDurMinMaxMethod(BuiltinClass &dur, keel::Allocator *clsAlloc, keel::StringRef mname, bool isMax)
{
    dur.methods.put(keel::String(mname, clsAlloc),
                    [isMax](Value &self, keel::ArrayRef<Value>, keel::usize nargout,
                            keel::MutArrayRef<Value> outs, CallContext &ctx) {
        auto *mr = allocOf(ctx);
        const keel::usize n = objects::count(self);
        if (n == 0u) {
            outs[0] = self;
            return;
        }
        keel::usize bestIdx = 0u;
        keel::f64 bestVal = durElem(self, 0u) ? durElem(self, 0u)->seconds : 0.0;
        for (keel::usize i = 1u; i < n; ++i) {
            const keel::f64 v = durElem(self, i) ? durElem(self, i)->seconds : 0.0;
            if (keel::is_nan(v))
                continue;
            if (keel::is_nan(bestVal) || (isMax ? (v > bestVal) : (v < bestVal))) {
                bestVal = v;
                bestIdx = i;
            }
        }
        const keel::StringRef fmt = durElem(self, 0u) ? durElem(self, 0u)->format.as_ref() : keel::StringRef("hh:mm:ss");
        outs[0] = makeDurationScalar(bestVal, fmt, mr);
        if (nargout >= 2u)
            outs[1] = Value::scalar(keel::as<keel::f64>(bestIdx + 1u), mr);
    });
}

ObjectMethod makeDurAddSubOp(keel::f64 sign)
{
    return [sign](Value &, keel::ArrayRef<Value> args, keel::usize, keel::MutArrayRef<Value> outs, CallContext &ctx) {
        auto *mr = allocOf(ctx);
        const Value &lhs = args[0];
        const Value &rhs = args[1];
        if (sign > 0.0 && lhs.isObject() && objects::classNameRef(lhs) == "duration"
            && rhs.isObject() && objects::classNameRef(rhs) == "datetime") {
            const Dims d = broadcastDims(lhs, rhs, "plus");
            const keel::usize n = d.numel();
            keel::Array<keel::f64> sds(mr);
            sds.resize(n);
            const auto *p0 = dtElem(rhs, 0u);
            for (keel::usize i = 0u; i < n; ++i) {
                const keel::f64 sec = durElem(lhs, objects::count(lhs) == 1u ? 0u : i)->seconds;
                const keel::f64 sd = dtElem(rhs, objects::count(rhs) == 1u ? 0u : i)->serialDay;
                sds[i] = sd + sec / keel::kSecondsPerDay;
            }
            outs[0] = makeDatetimeArray(d, sds.as_ref(),
                                        p0 ? p0->format.as_ref() : keel::StringRef(""),
                                        p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
            return;
        }
        if (!lhs.isObject() || objects::classNameRef(lhs) != "duration"
            || !rhs.isObject() || objects::classNameRef(rhs) != "duration")
            throw Error("numkit:duration:TypeMismatch: Both operands must be durations.");
        const Dims d = broadcastDims(lhs, rhs, sign > 0.0 ? "plus" : "minus");
        const keel::usize n = d.numel();
        keel::Array<keel::f64> secs(mr);
        secs.resize(n);
        const keel::StringRef fmt = durElem(lhs, 0u) ? durElem(lhs, 0u)->format.as_ref() : keel::StringRef("hh:mm:ss");
        for (keel::usize i = 0u; i < n; ++i) {
            const keel::f64 s1 = durElem(lhs, objects::count(lhs) == 1u ? 0u : i)->seconds;
            const keel::f64 s2 = durElem(rhs, objects::count(rhs) == 1u ? 0u : i)->seconds;
            secs[i] = s1 + sign * s2;
        }
        outs[0] = makeDurationArray(d, secs.as_ref(), fmt, mr);
    };
}

ObjectMethod makeDurScaleOp(bool divide)
{
    return [divide](Value &, keel::ArrayRef<Value> args, keel::usize, keel::MutArrayRef<Value> outs, CallContext &ctx) {
        auto *mr = allocOf(ctx);
        const Value &lhs = args[0];
        const Value &rhs = args[1];
        if (divide && lhs.isObject() && rhs.isObject()
            && objects::classNameRef(lhs) == "duration" && objects::classNameRef(rhs) == "duration") {
            const Dims d = broadcastDims(lhs, rhs, "rdivide");
            const keel::usize n = d.numel();
            if (n == 1u) {
                outs[0] = Value::scalar(durElem(lhs, 0u)->seconds / durElem(rhs, 0u)->seconds, mr);
                return;
            }
            Value out = d.isEmpty()
                            ? Value::forDims(d, ValueType::DOUBLE, mr)
                            : Value::forDimsUninit(d, ValueType::DOUBLE, mr);
            for (keel::usize i = 0u; i < n; ++i) {
                const keel::f64 s1 = durElem(lhs, objects::count(lhs) == 1u ? 0u : i)->seconds;
                const keel::f64 s2 = durElem(rhs, objects::count(rhs) == 1u ? 0u : i)->seconds;
                out.dataMut<keel::f64>()[i] = s1 / s2;
            }
            outs[0] = keel::move(out);
            return;
        }
        const Value &dVal = lhs.isObject() ? lhs : rhs;
        const Value &nVal = lhs.isObject() ? rhs : lhs;
        const Dims d = broadcastDims(dVal, nVal, divide ? "rdivide" : "times");
        const keel::usize n = d.numel();
        keel::Array<keel::f64> secs(mr);
        secs.resize(n);
        const keel::StringRef fmt = durElem(dVal, 0u) ? durElem(dVal, 0u)->format.as_ref() : keel::StringRef("hh:mm:ss");
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        const bool nScalar = (nVal.numel() == 1u);
        const keel::f64 kScalar = nScalar ? nVal.toScalar() : 0.0;
        const keel::ArrayRef<keel::f64> nView = nScalar ? keel::ArrayRef<keel::f64>{} : coerce::viewDouble(nVal, scratch);
        for (keel::usize i = 0u; i < n; ++i) {
            const keel::f64 s = durElem(dVal, objects::count(dVal) == 1u ? 0u : i)->seconds;
            const keel::f64 k = nScalar ? kScalar : nView[i];
            secs[i] = divide ? (s / k) : (s * k);
        }
        outs[0] = makeDurationArray(d, secs.as_ref(), fmt, mr);
    };
}

ObjectMethod makeDurCmpOp(keel::i32 mode)
{
    return [mode](Value &, keel::ArrayRef<Value> args, keel::usize, keel::MutArrayRef<Value> outs, CallContext &ctx) {
        auto *mr = allocOf(ctx);
        const Value &lhs = args[0];
        const Value &rhs = args[1];
        if (!lhs.isObject() || !rhs.isObject()
            || objects::classNameRef(lhs) != "duration" || objects::classNameRef(rhs) != "duration") {
            outs[0] = Value::logicalScalar(mode == 1, mr);
            return;
        }
        const Dims d = broadcastDims(lhs, rhs, "relop");
        const keel::usize n = d.numel();
        auto cmp1 = [mode](keel::f64 a, keel::f64 b) -> bool {
            switch (mode) {
            case 0: return keel::abs(a - b) <= 1e-9;
            case 1: return !(keel::abs(a - b) <= 1e-9);
            case 2: return a < b - 1e-9;
            case 3: return a <= b + 1e-9;
            case 4: return a > b + 1e-9;
            case 5: return a >= b - 1e-9;
            default: return false;
            }
        };
        if (n == 1u) {
            outs[0] = Value::logicalScalar(cmp1(durElem(lhs, 0u)->seconds, durElem(rhs, 0u)->seconds), mr);
            return;
        }
        Value out = d.isEmpty()
                        ? Value::forDims(d, ValueType::LOGICAL, mr)
                        : Value::forDimsUninit(d, ValueType::LOGICAL, mr);
        for (keel::usize i = 0u; i < n; ++i) {
            const keel::f64 s1 = durElem(lhs, objects::count(lhs) == 1u ? 0u : i)->seconds;
            const keel::f64 s2 = durElem(rhs, objects::count(rhs) == 1u ? 0u : i)->seconds;
            out.logicalSpanMut().data()[i] = cmp1(s1, s2) ? 1u : 0u;
        }
        outs[0] = keel::move(out);
    };
}

} // namespace

void registerDurationClass(PluginContext &ctx)
{
    keel::Allocator *clsAlloc = ctx.allocator() ? ctx.allocator() : keel::default_allocator();
    BuiltinClass dur;
    dur.name = keel::String("duration", clsAlloc);
    dur.isHandle = false;
    dur.propNames.push_back(keel::String("Format", clsAlloc));

    dur.construct = [](keel::ArrayRef<Value> args, CallContext &c) -> Value {
        return duration(args, allocOf(c));
    };
    dur.propGet = [](const Value &self, keel::StringRef name, Value &out, CallContext &c) -> bool {
        if (name == "Format") {
            const auto *p = durElem(self, 0u);
            out = Value::fromString(p ? p->format.as_ref() : keel::StringRef("hh:mm:ss"), allocOf(c));
            return true;
        }
        return false;
    };
    dur.propSet = [](Value &self, keel::StringRef name, const Value &val, CallContext &) -> bool {
        if (name == "Format") {
            const keel::String f = val.toString();
            for (keel::usize i = 0u; i < objects::count(self); ++i)
                if (auto *p = durElemMut(self, i))
                    p->format.assign(f.as_ref());
            return true;
        }
        return false;
    };

    addDurUnitMethod(dur, clsAlloc, "seconds", 1.0);
    addDurUnitMethod(dur, clsAlloc, "milliseconds", 0.001);
    addDurUnitMethod(dur, clsAlloc, "minutes", 60.0);
    addDurUnitMethod(dur, clsAlloc, "hours", 3600.0);
    addDurUnitMethod(dur, clsAlloc, "days", keel::kSecondsPerDay);
    addDurUnitMethod(dur, clsAlloc, "years", keel::kSecondsPerMeanYear);

    dur.methods.put(keel::String("char", clsAlloc),
                    [](Value &self, keel::ArrayRef<Value>, keel::usize, keel::MutArrayRef<Value> outs, CallContext &c) {
        const auto *p = durElem(self, 0u);
        outs[0] = Value::fromString(
            p ? formatDurationElem(p->seconds, p->format) : keel::String::from("00:00:00"), allocOf(c));
    });
    dur.methods.put(keel::String("string", clsAlloc),
                    [](Value &self, keel::ArrayRef<Value>, keel::usize, keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = objects::count(self);
        Value s = strings::array(self.dims().rows(), self.dims().cols(), mr);
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *p = durElem(self, i);
            strings::elemSet(s, i, p ? formatDurationElem(p->seconds, p->format) : keel::String::from("00:00:00"));
        }
        outs[0] = keel::move(s);
    });
    dur.methods.put(keel::String("hms", clsAlloc),
                    [](Value &self, keel::ArrayRef<Value>, keel::usize nargout, keel::MutArrayRef<Value> outs, CallContext &c) {
        argcheck::checkNargout(nargout, 3u, "hms");
        const keel::usize nOut = keel::min<keel::usize>(outs.size(), keel::max<keel::usize>(1u, nargout));
        hms(self, keel::MutArrayRef<Value>(outs.data(), nOut), allocOf(c));
    });
    dur.ops.put(keel::String("uminus", clsAlloc),
                [](Value &self, keel::ArrayRef<Value>, keel::usize, keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = objects::count(self);
        keel::Array<keel::f64> secs(mr);
        secs.resize(n);
        const keel::StringRef fmt = durElem(self, 0u) ? durElem(self, 0u)->format.as_ref() : keel::StringRef("hh:mm:ss");
        for (keel::usize i = 0u; i < n; ++i)
            secs[i] = -(durElem(self, i) ? durElem(self, i)->seconds : 0.0);
        outs[0] = makeDurationArray(self.dims(), secs.as_ref(), fmt, mr);
    });
    dur.ops.put(keel::String("uplus", clsAlloc),
                [](Value &self, keel::ArrayRef<Value>, keel::usize, keel::MutArrayRef<Value> outs, CallContext &) {
        outs[0] = self;
    });
    dur.methods.put(keel::String("abs", clsAlloc),
                    [](Value &self, keel::ArrayRef<Value>, keel::usize, keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = objects::count(self);
        keel::Array<keel::f64> secs(mr);
        secs.resize(n);
        const keel::StringRef fmt = durElem(self, 0u) ? durElem(self, 0u)->format.as_ref() : keel::StringRef("hh:mm:ss");
        for (keel::usize i = 0u; i < n; ++i)
            secs[i] = keel::abs(durElem(self, i) ? durElem(self, i)->seconds : 0.0);
        outs[0] = makeDurationArray(self.dims(), secs.as_ref(), fmt, mr);
    });
    addDurMinMaxMethod(dur, clsAlloc, "min", false);
    addDurMinMaxMethod(dur, clsAlloc, "max", true);
    dur.ops.put(keel::String("plus", clsAlloc), makeDurAddSubOp(+1.0));
    dur.ops.put(keel::String("minus", clsAlloc), makeDurAddSubOp(-1.0));
    dur.ops.put(keel::String("times", clsAlloc), makeDurScaleOp(false));
    dur.ops.put(keel::String("mtimes", clsAlloc), makeDurScaleOp(false));
    dur.ops.put(keel::String("rdivide", clsAlloc), makeDurScaleOp(true));
    dur.ops.put(keel::String("mrdivide", clsAlloc), makeDurScaleOp(true));
    dur.ops.put(keel::String("eq", clsAlloc), makeDurCmpOp(0));
    dur.ops.put(keel::String("ne", clsAlloc), makeDurCmpOp(1));
    dur.ops.put(keel::String("lt", clsAlloc), makeDurCmpOp(2));
    dur.ops.put(keel::String("le", clsAlloc), makeDurCmpOp(3));
    dur.ops.put(keel::String("gt", clsAlloc), makeDurCmpOp(4));
    dur.ops.put(keel::String("ge", clsAlloc), makeDurCmpOp(5));
    dur.dispText = [](const Value &self) -> keel::String {
        const keel::usize R = self.dims().rows(), C = self.dims().cols();
        keel::String os;
        if (R * C == 0u) {
            keel::format_into(os, "  {}\xC3\x97{} empty duration array\n", R, C);
            return os;
        }
        if (R * C > 1u) keel::format_into(os, "  {}\xC3\x97{} duration array\n\n", R, C);
        else os.append("  duration\n\n");
        for (keel::usize r = 0u; r < R; ++r) {
            os.append("   ");
            for (keel::usize c = 0u; c < C; ++c) {
                const auto *p = durElem(self, c * R + r);
                os.push_back(' ');
                os.append(p ? formatDurationElem(p->seconds, p->format).as_ref() : keel::StringRef("00:00:00"));
                if (c + 1u < C) os.append("   ");
            }
            os.push_back('\n');
        }
        return os;
    };
    ctx.registerClass(keel::move(dur));
}

keel::f64 parseDurationString(keel::StringRef raw, keel::StringRef inFmt)
{
    keel::StringRef trimmed = raw.trim();
    if (trimmed.empty() || trimmed.equals_ignore_ascii_case("nan"))
        return keel::kNaN;
    keel::f64 sign = 1.0;
    if (trimmed[0u] == '-') {
        sign = -1.0;
        trimmed = trimmed.substr(1u).trim();
    } else if (trimmed[0u] == '+') {
        trimmed = trimmed.substr(1u).trim();
    }
    if (trimmed.empty())
        throw Error("numkit:duration:ParseError: Invalid empty duration string.");

    keel::StringRef parts[4];
    keel::usize nParts = 0u;
    keel::usize start = 0u;
    for (keel::usize i = 0u; i <= trimmed.size(); ++i) {
        if (i == trimmed.size() || trimmed[i] == ':') {
            if (nParts >= 4u)
                throw Error(keel::format("numkit:duration:ParseError: Unable to parse duration text '{}'.", raw).c_str());
            parts[nParts++] = trimmed.substr(start, i - start);
            start = i + 1u;
        }
    }

    auto parsePartNonNeg = [&](keel::StringRef tok, bool allowFrac) -> keel::f64 {
        if (tok.empty())
            throw Error(keel::format("numkit:duration:ParseError: Unable to parse duration text '{}'.", raw).c_str());
        bool seenDot = false;
        for (keel::usize j = 0u; j < tok.size(); ++j) {
            const char ch = tok[j];
            if (ch == '.') {
                if (!allowFrac || seenDot)
                    throw Error(keel::format("numkit:duration:ParseError: Unable to parse duration text '{}'.", raw).c_str());
                seenDot = true;
            } else if (!keel::is_ascii_digit(ch)) {
                throw Error(keel::format("numkit:duration:ParseError: Unable to parse duration text '{}'.", raw).c_str());
            }
        }
        const auto parsed = keel::parse_f64(tok);
        if (!parsed.is_ok() || !keel::is_finite(parsed.value()) || parsed.value() < 0.0)
            throw Error(keel::format("numkit:duration:ParseError: Unable to parse duration text '{}'.", raw).c_str());
        return parsed.value();
    };

    if (!inFmt.empty()) {
        if (inFmt.equals_ignore_ascii_case("dd:hh:mm:ss") || inFmt.starts_with("dd:hh:mm:ss.")) {
            if (nParts != 4u)
                throw Error(keel::format("numkit:duration:ParseError: Duration '{}' does not match InputFormat '{}'.", raw, inFmt).c_str());
            return sign * (parsePartNonNeg(parts[0], false) * keel::kSecondsPerDay
                           + parsePartNonNeg(parts[1], false) * 3600.0
                           + parsePartNonNeg(parts[2], false) * 60.0
                           + parsePartNonNeg(parts[3], true));
        }
        if (inFmt.equals_ignore_ascii_case("hh:mm:ss") || inFmt.starts_with("hh:mm:ss.")) {
            if (nParts != 3u)
                throw Error(keel::format("numkit:duration:ParseError: Duration '{}' does not match InputFormat '{}'.", raw, inFmt).c_str());
            return sign * (parsePartNonNeg(parts[0], false) * 3600.0
                           + parsePartNonNeg(parts[1], false) * 60.0
                           + parsePartNonNeg(parts[2], true));
        }
        if (inFmt.equals_ignore_ascii_case("mm:ss") || inFmt.starts_with("mm:ss.")) {
            if (nParts != 2u)
                throw Error(keel::format("numkit:duration:ParseError: Duration '{}' does not match InputFormat '{}'.", raw, inFmt).c_str());
            return sign * (parsePartNonNeg(parts[0], false) * 60.0
                           + parsePartNonNeg(parts[1], true));
        }
        if (inFmt.equals_ignore_ascii_case("hh:mm")) {
            if (nParts != 2u)
                throw Error(keel::format("numkit:duration:ParseError: Duration '{}' does not match InputFormat '{}'.", raw, inFmt).c_str());
            return sign * (parsePartNonNeg(parts[0], false) * 3600.0
                           + parsePartNonNeg(parts[1], true) * 60.0);
        }
        throw Error(keel::format("numkit:duration:InvalidInputFormat: Unsupported duration InputFormat '{}'.", inFmt).c_str());
    }

    if (nParts == 3u) {
        return sign * (parsePartNonNeg(parts[0], false) * 3600.0
                       + parsePartNonNeg(parts[1], false) * 60.0
                       + parsePartNonNeg(parts[2], true));
    }
    if (nParts == 4u) {
        return sign * (parsePartNonNeg(parts[0], false) * keel::kSecondsPerDay
                       + parsePartNonNeg(parts[1], false) * 3600.0
                       + parsePartNonNeg(parts[2], false) * 60.0
                       + parsePartNonNeg(parts[3], true));
    }
    throw Error(keel::format("numkit:duration:ParseError: Unable to parse duration text '{}'.", raw).c_str());
}

} // namespace detail

Value duration(keel::ArrayRef<Value> args, keel::Allocator *mr)
{
    keel::String fmt = keel::String::from("hh:mm:ss", mr);
    keel::String inFmt(mr);
    keel::usize nPos = args.size();
    while (nPos >= 2u && args[nPos - 2u].isText()) {
        keel::String k = args[nPos - 2u].toString();
        k.to_ascii_lower_in_place();
        if (k == "format") {
            fmt = args[nPos - 1u].toString();
            nPos -= 2u;
        } else if (k == "inputformat") {
            inFmt = args[nPos - 1u].toString();
            nPos -= 2u;
        } else {
            break;
        }
    }
    if (nPos == 0u)
        return detail::makeDurationScalar(0.0, fmt.as_ref(), mr);
    if (nPos == 1u && (args[0].isText() || args[0].isCell())) {
        if (args[0].isChar()) {
            const keel::usize R = args[0].dims().rows();
            const keel::usize C = args[0].dims().cols();
            if (R <= 1u) {
                const keel::f64 sec = detail::parseDurationString(args[0].toString(), inFmt.as_ref());
                return detail::makeDurationScalar(sec, fmt.as_ref(), mr);
            }
            keel::Array<keel::f64> secs(mr);
            secs.resize(R);
            const keel::ArrayRef<char> cd = args[0].span<char>();
            for (keel::usize r = 0u; r < R; ++r) {
                keel::String rowStr(mr);
                rowStr.resize(C, ' ');
                for (keel::usize c = 0u; c < C; ++c)
                    rowStr[c] = cd[c * R + r];
                secs[r] = detail::parseDurationString(rowStr.as_ref(), inFmt.as_ref());
            }
            return detail::makeDurationArray(Dims(R, 1u), secs.as_ref(), fmt.as_ref(), mr);
        }
        if (args[0].isString()) {
            const keel::usize n = args[0].numel();
            keel::Array<keel::f64> secs(mr);
            secs.resize(n);
            for (keel::usize i = 0u; i < n; ++i) {
                secs[i] = strings::isMissing(args[0], i)
                              ? keel::kNaN
                              : detail::parseDurationString(strings::elem(args[0], i), inFmt.as_ref());
            }
            return detail::makeDurationArray(args[0].dims(), secs.as_ref(), fmt.as_ref(), mr);
        }
        const keel::usize n = args[0].numel();
        keel::Array<keel::f64> secs(mr);
        secs.resize(n);
        for (keel::usize i = 0u; i < n; ++i) {
            const Value &elem = cells::at(args[0], i);
            if (!elem.isText())
                throw Error("numkit:duration:InvalidCellElement: Cell elements passed to duration must be text.");
            secs[i] = (elem.isString() && strings::isMissing(elem, 0u))
                          ? keel::kNaN
                          : detail::parseDurationString(elem.toString(), inFmt.as_ref());
        }
        return detail::makeDurationArray(args[0].dims(), secs.as_ref(), fmt.as_ref(), mr);
    }
    if (nPos == 1u && args[0].isNumeric() && args[0].dims().cols() == 3u) {
        const keel::usize R = args[0].dims().rows();
        keel::Array<keel::f64> secs(mr);
        secs.resize(R);
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        const keel::ArrayRef<keel::f64> av = coerce::viewDouble(args[0], scratch);
        for (keel::usize r = 0u; r < R; ++r)
            secs[r] = av[r] * 3600.0 + av[r + R] * 60.0 + av[r + 2u * R];
        return detail::makeDurationArray(Dims(R, 1u), secs.as_ref(), fmt.as_ref(), mr);
    }
    if (nPos == 3u || nPos == 4u) {
        const Dims d = detail::resolveBroadcastDims(args, nPos, "duration");
        const keel::usize n = d.numel();
        keel::Array<keel::f64> secs(mr);
        secs.resize(n);
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        keel::ArrayRef<keel::f64> argViews[4];
        keel::f64 argScalars[4] = {};
        bool argIsScalar[4] = {};
        for (keel::usize k = 0u; k < nPos; ++k) {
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
            const keel::f64 ms = (nPos == 4u) ? elem(3u, i) : 0.0;
            secs[i] = elem(0u, i) * 3600.0 + elem(1u, i) * 60.0 + elem(2u, i) + ms * 0.001;
        }
        return detail::makeDurationArray(d, secs.as_ref(), fmt.as_ref(), mr);
    }
    throw Error("numkit:duration:InvalidArgs: Expected duration(H, MI, S) or duration([H MI S]).");
}

Value seconds(const Value &x, keel::Allocator *mr) { return detail::constructDurationFromUnit(x, 1.0, "s", "seconds", mr); }
Value milliseconds(const Value &x, keel::Allocator *mr) { return detail::constructDurationFromUnit(x, 0.001, "s", "milliseconds", mr); }
Value minutes(const Value &x, keel::Allocator *mr) { return detail::constructDurationFromUnit(x, 60.0, "m", "minutes", mr); }
Value hours(const Value &x, keel::Allocator *mr) { return detail::constructDurationFromUnit(x, 3600.0, "h", "hours", mr); }
Value days(const Value &x, keel::Allocator *mr) { return detail::constructDurationFromUnit(x, keel::kSecondsPerDay, "d", "days", mr); }
Value years(const Value &x, keel::Allocator *mr) { return detail::constructDurationFromUnit(x, keel::kSecondsPerMeanYear, "y", "years", mr); }

Value isduration(const Value &x, keel::Allocator *mr)
{
    return Value::logicalScalar(x.isObject() && objects::classNameRef(x) == "duration", mr);
}

} // namespace numkit::time
