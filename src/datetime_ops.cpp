// src/datetime_ops.cpp
// datetime arithmetic/relational operators, between/dateshift/linspace/colon, and class registration.

#include "time_internal.hpp"
#include <numkit/value/object.hpp>
#include <numkit/value/coercions.hpp>

namespace numkit::time::detail {

namespace {

ObjectMethod makeDtCmpOp(keel::i32 mode)
{
    return [mode](Value &, keel::ArrayRef<Value> args, keel::usize, keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        Value lhs = args[0];
        Value rhs = args[1];
        if (lhs.isText())
            lhs = makeDatetimeScalar(parseDateTimeString(lhs.toString(), mr), "", "", mr);
        if (rhs.isText())
            rhs = makeDatetimeScalar(parseDateTimeString(rhs.toString(), mr), "", "", mr);
        if (!lhs.isObject() || !rhs.isObject()
            || numkit::objects::classNameRef(lhs) != "datetime" || numkit::objects::classNameRef(rhs) != "datetime") {
            outs[0] = Value::logicalScalar(mode == 1, mr);
            return;
        }
        const Dims d = broadcastDims(lhs, rhs, "relop");
        const keel::usize n = d.numel();
        constexpr keel::f64 kTol = 1e-9 / keel::kSecondsPerDay;
        keel::unused(kTol);
        auto cmp1 = [mode](keel::f64 a, keel::f64 b) -> bool {
            if (keel::is_nan(a) || keel::is_nan(b))
                return mode == 1;
            switch (mode) {
            case 0: return keel::abs(a - b) <= kTol;
            case 1: return !(keel::abs(a - b) <= kTol);
            case 2: return a < b - kTol;
            case 3: return a <= b + kTol;
            case 4: return a > b + kTol;
            case 5: return a >= b - kTol;
            default: return false;
            }
        };
        if (n == 1u) {
            outs[0] = Value::logicalScalar(cmp1(dtElem(lhs, 0u)->serialDay, dtElem(rhs, 0u)->serialDay), mr);
            return;
        }
        Value out = d.isEmpty()
                        ? Value::forDims(d, ValueType::LOGICAL, mr)
                        : Value::forDimsUninit(d, ValueType::LOGICAL, mr);
        for (keel::usize i = 0u; i < n; ++i) {
            const keel::f64 s1 = dtElem(lhs, numkit::objects::count(lhs) == 1u ? 0u : i)->serialDay;
            const keel::f64 s2 = dtElem(rhs, numkit::objects::count(rhs) == 1u ? 0u : i)->serialDay;
            out.logicalSpanMut().data()[i] = cmp1(s1, s2) ? 1u : 0u;
        }
        outs[0] = keel::move(out);
    };
}

} // namespace

void attachDatetimeOpsAndMethods(BuiltinClass &dt, keel::Allocator *clsAlloc)
{
    dt.methods.put(keel::String("diff", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value>, keel::usize,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = numkit::objects::count(self);
        if (n <= 1u) {
            outs[0] = makeDurationArray(Dims(1u, 0u), keel::ArrayRef<keel::f64>{}, "hh:mm:ss", mr);
            return;
        }
        keel::Array<keel::f64> secs(mr);
        secs.resize(n - 1u);
        for (keel::usize i = 0u; i + 1u < n; ++i)
            secs[i] = (dtElem(self, i + 1u)->serialDay - dtElem(self, i)->serialDay) * keel::kSecondsPerDay;
        const Dims outDims = (self.dims().rows() > 1u && self.dims().cols() == 1u)
                                 ? Dims(n - 1u, 1u) : Dims(1u, n - 1u);
        outs[0] = makeDurationArray(outDims, secs.as_ref(), "hh:mm:ss", mr);
    });

    dt.methods.put(keel::String("between", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        if (args.empty() || !args[0].isObject() || numkit::objects::classNameRef(args[0]) != "datetime")
            throw Error("numkit:between:InvalidInput: Expected two datetime inputs.");
        auto *mr = allocOf(c);
        const Value &rhs = args[0];
        const Dims d = broadcastDims(self, rhs, "between");
        const keel::usize n = d.numel();
        keel::Array<CalDurElemPayload> items(mr);
        items.resize(n);
        for (keel::usize i = 0u; i < n; ++i) {
            const keel::f64 sd1 = dtElem(self, numkit::objects::count(self) == 1u ? 0u : i)->serialDay;
            const keel::f64 sd2 = dtElem(rhs, numkit::objects::count(rhs) == 1u ? 0u : i)->serialDay;
            const keel::CivilDateTime c1 = keel::decompose_serial_day(sd1);
            const keel::CivilDateTime c2 = keel::decompose_serial_day(sd2);
            const keel::i64 months = (c2.year - c1.year) * 12 + (c2.month - c1.month);
            const keel::f64 anchor = addCalendarMonths(sd1, months, 0, 0.0);
            const keel::f64 remDays = sd2 - anchor;
            const keel::i64 wholeDays = keel::as<keel::i64>(keel::trunc(remDays));
            const keel::f64 remSec = (remDays - keel::as<keel::f64>(wholeDays)) * keel::kSecondsPerDay;
            items[i] = CalDurElemPayload(months, wholeDays, remSec);
        }
        outs[0] = makeCalDurArray(d, items.as_ref(), mr);
    });

    dt.methods.put(keel::String("dateshift", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        if (args.size() < 2u)
            throw Error("numkit:dateshift:NotEnoughInputs: Expected dateshift(t, 'start'|'end', unit).");
        auto *mr = allocOf(c);
        keel::String rule = args[0].toString();
        keel::String unit = args[1].toString();
        rule.to_ascii_lower_in_place();
        unit.to_ascii_lower_in_place();
        const bool isEnd = (rule == "end");
        const keel::usize n = numkit::objects::count(self);
        keel::Array<keel::f64> sds(mr);
        sds.resize(n);
        const auto *p0 = dtElem(self, 0u);
        for (keel::usize i = 0u; i < n; ++i) {
            const keel::CivilDateTime cv = keel::decompose_serial_day(dtElem(self, i)->serialDay);
            if (cv.is_nat) {
                sds[i] = keel::kNaN;
                continue;
            }
            const keel::f64 y = keel::as<keel::f64>(cv.year);
            if (unit == "year" || unit == "years") {
                sds[i] = isEnd ? keel::compose_serial_day(y, 12.0, 31.0)
                               : keel::compose_serial_day(y, 1.0, 1.0);
            } else if (unit == "quarter" || unit == "quarters") {
                const keel::i32 q = (cv.month - 1) / 3 + 1;
                const keel::i32 mStart = (q - 1) * 3 + 1;
                const keel::i32 mEnd = q * 3;
                sds[i] = isEnd ? keel::compose_serial_day(y, keel::as<keel::f64>(mEnd),
                                                          keel::as<keel::f64>(keel::days_in_month(cv.year, mEnd)))
                               : keel::compose_serial_day(y, keel::as<keel::f64>(mStart), 1.0);
            } else if (unit == "month" || unit == "months") {
                sds[i] = isEnd ? keel::compose_serial_day(y, keel::as<keel::f64>(cv.month),
                                                          keel::as<keel::f64>(keel::days_in_month(cv.year, cv.month)))
                               : keel::compose_serial_day(y, keel::as<keel::f64>(cv.month), 1.0);
            } else if (unit == "day" || unit == "days") {
                sds[i] = keel::compose_serial_day(y, keel::as<keel::f64>(cv.month),
                                                  keel::as<keel::f64>(cv.day) + (isEnd ? 1.0 : 0.0));
            } else if (unit == "hour" || unit == "hours") {
                sds[i] = keel::compose_serial_day(y, keel::as<keel::f64>(cv.month), keel::as<keel::f64>(cv.day),
                                                  keel::as<keel::f64>(cv.hour + (isEnd ? 1 : 0)), 0.0, 0.0);
            } else if (unit == "minute" || unit == "minutes") {
                sds[i] = keel::compose_serial_day(y, keel::as<keel::f64>(cv.month), keel::as<keel::f64>(cv.day),
                                                  keel::as<keel::f64>(cv.hour),
                                                  keel::as<keel::f64>(cv.minute + (isEnd ? 1 : 0)), 0.0);
            } else {
                sds[i] = keel::compose_serial_day(y, keel::as<keel::f64>(cv.month), keel::as<keel::f64>(cv.day));
            }
        }
        outs[0] = makeDatetimeArray(self.dims(), sds.as_ref(),
                                    p0 ? p0->format.as_ref() : keel::StringRef(""),
                                    p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
    });

    dt.methods.put(keel::String("linspace", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        if (args.empty() || !args[0].isObject() || numkit::objects::classNameRef(args[0]) != "datetime")
            throw Error("numkit:linspace:InvalidInput: Expected datetime endpoints.");
        auto *mr = allocOf(c);
        const keel::usize nPts = (args.size() >= 2u)
                                     ? keel::as<keel::usize>(keel::max(0.0, keel::floor(args[1].toScalar())))
                                     : 100u;
        const keel::f64 sd1 = dtElem(self, 0u)->serialDay;
        const keel::f64 sd2 = dtElem(args[0], 0u)->serialDay;
        const auto *p0 = dtElem(self, 0u);
        keel::Array<keel::f64> sds(mr);
        sds.resize(nPts);
        if (nPts == 1u) {
            sds[0] = sd2;
        } else if (nPts > 1u) {
            for (keel::usize i = 0u; i < nPts; ++i) {
                const keel::f64 t = keel::as<keel::f64>(i) / keel::as<keel::f64>(nPts - 1u);
                sds[i] = sd1 + t * (sd2 - sd1);
            }
            sds[nPts - 1u] = sd2;
        }
        outs[0] = makeDatetimeArray(Dims(1u, nPts), sds.as_ref(),
                                    p0 ? p0->format.as_ref() : keel::StringRef(""),
                                    p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
    });

    dt.ops.put(keel::String("plus", clsAlloc),
               [](Value &, keel::ArrayRef<Value> args, keel::usize, keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const Value &lhs = args[0];
        const Value &rhs = args[1];
        const Value &dtVal = (lhs.isObject() && numkit::objects::classNameRef(lhs) == "datetime") ? lhs : rhs;
        const Value &other = (&dtVal == &lhs) ? rhs : lhs;
        const auto *p0 = dtElem(dtVal, 0u);
        const Dims d = broadcastDims(dtVal, other, "plus");
        const keel::usize n = d.numel();
        keel::Array<keel::f64> sds(mr);
        sds.resize(n);
        if (other.isObject() && numkit::objects::classNameRef(other) == "calendarDuration") {
            for (keel::usize i = 0u; i < n; ++i) {
                const keel::f64 sd = dtElem(dtVal, numkit::objects::count(dtVal) == 1u ? 0u : i)->serialDay;
                const auto *cp = calElem(other, numkit::objects::count(other) == 1u ? 0u : i);
                sds[i] = addCalendarMonths(sd, cp->months, cp->days, cp->seconds);
            }
        } else if (other.isObject() && numkit::objects::classNameRef(other) == "duration") {
            for (keel::usize i = 0u; i < n; ++i) {
                const keel::f64 sd = dtElem(dtVal, numkit::objects::count(dtVal) == 1u ? 0u : i)->serialDay;
                const keel::f64 sec = durElem(other, numkit::objects::count(other) == 1u ? 0u : i)->seconds;
                sds[i] = sd + sec / keel::kSecondsPerDay;
            }
        } else if (other.isNumeric() || other.isLogical()) {
            keel::ArenaTemp scratch = keel::get_scratch(mr);
            const bool otherScalar = (other.numel() == 1u);
            const keel::f64 dyScalar = otherScalar ? other.toScalar() : 0.0;
            const keel::ArrayRef<keel::f64> otherView = otherScalar ? keel::ArrayRef<keel::f64>{} : numkit::coerce::viewDouble(other, scratch);
            for (keel::usize i = 0u; i < n; ++i)
                sds[i] = dtElem(dtVal, numkit::objects::count(dtVal) == 1u ? 0u : i)->serialDay
                       + (otherScalar ? dyScalar : otherView[i]);
        } else {
            throw Error(keel::format("numkit:datetime:InvalidPlusOperand: Cannot add value of type '{}' to a datetime.",
                                     mtypeName(other.type())).c_str());
        }
        outs[0] = makeDatetimeArray(d, sds.as_ref(),
                                    p0 ? p0->format.as_ref() : keel::StringRef(""),
                                    p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
    });

    dt.ops.put(keel::String("minus", clsAlloc),
               [](Value &, keel::ArrayRef<Value> args, keel::usize, keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const Value &lhs = args[0];
        const Value &rhs = args[1];
        if (!lhs.isObject() || numkit::objects::classNameRef(lhs) != "datetime")
            throw Error("numkit:datetime:InvalidMinus: Cannot subtract a datetime from a non-datetime.");
        if (rhs.isObject() && numkit::objects::classNameRef(rhs) == "datetime") {
            const Dims d = broadcastDims(lhs, rhs, "minus");
            const keel::usize n = d.numel();
            keel::Array<keel::f64> secs(mr);
            secs.resize(n);
            for (keel::usize i = 0u; i < n; ++i) {
                const keel::f64 sd1 = dtElem(lhs, numkit::objects::count(lhs) == 1u ? 0u : i)->serialDay;
                const keel::f64 sd2 = dtElem(rhs, numkit::objects::count(rhs) == 1u ? 0u : i)->serialDay;
                secs[i] = (sd1 - sd2) * keel::kSecondsPerDay;
            }
            outs[0] = makeDurationArray(d, secs.as_ref(), "hh:mm:ss", mr);
            return;
        }
        const auto *p0 = dtElem(lhs, 0u);
        const Dims d = broadcastDims(lhs, rhs, "minus");
        const keel::usize n = d.numel();
        keel::Array<keel::f64> sds(mr);
        sds.resize(n);
        if (rhs.isObject() && numkit::objects::classNameRef(rhs) == "calendarDuration") {
            for (keel::usize i = 0u; i < n; ++i) {
                const keel::f64 sd = dtElem(lhs, numkit::objects::count(lhs) == 1u ? 0u : i)->serialDay;
                const auto *cp = calElem(rhs, numkit::objects::count(rhs) == 1u ? 0u : i);
                sds[i] = addCalendarMonths(sd, -cp->months, -cp->days, -cp->seconds);
            }
        } else if (rhs.isObject() && numkit::objects::classNameRef(rhs) == "duration") {
            for (keel::usize i = 0u; i < n; ++i) {
                const keel::f64 sd = dtElem(lhs, numkit::objects::count(lhs) == 1u ? 0u : i)->serialDay;
                const keel::f64 sec = durElem(rhs, numkit::objects::count(rhs) == 1u ? 0u : i)->seconds;
                sds[i] = sd - sec / keel::kSecondsPerDay;
            }
        } else if (rhs.isNumeric() || rhs.isLogical()) {
            keel::ArenaTemp scratch = keel::get_scratch(mr);
            const bool rhsScalar = (rhs.numel() == 1u);
            const keel::f64 dyScalar = rhsScalar ? rhs.toScalar() : 0.0;
            const keel::ArrayRef<keel::f64> rhsView = rhsScalar ? keel::ArrayRef<keel::f64>{} : numkit::coerce::viewDouble(rhs, scratch);
            for (keel::usize i = 0u; i < n; ++i)
                sds[i] = dtElem(lhs, numkit::objects::count(lhs) == 1u ? 0u : i)->serialDay
                       - (rhsScalar ? dyScalar : rhsView[i]);
        } else {
            throw Error(keel::format("numkit:datetime:InvalidMinusOperand: Cannot subtract value of type '{}' from a datetime.",
                                     mtypeName(rhs.type())).c_str());
        }
        outs[0] = makeDatetimeArray(d, sds.as_ref(),
                                    p0 ? p0->format.as_ref() : keel::StringRef(""),
                                    p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
    });

    dt.ops.put(keel::String("eq", clsAlloc), makeDtCmpOp(0));
    dt.ops.put(keel::String("ne", clsAlloc), makeDtCmpOp(1));
    dt.ops.put(keel::String("lt", clsAlloc), makeDtCmpOp(2));
    dt.ops.put(keel::String("le", clsAlloc), makeDtCmpOp(3));
    dt.ops.put(keel::String("gt", clsAlloc), makeDtCmpOp(4));
    dt.ops.put(keel::String("ge", clsAlloc), makeDtCmpOp(5));

    dt.ops.put(keel::String("colon", clsAlloc),
               [](Value &, keel::ArrayRef<Value> args, keel::usize, keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const Value &startVal = args[0];
        const Value &stopVal = (args.size() == 3u) ? args[2] : args[1];
        if (!startVal.isObject() || numkit::objects::classNameRef(startVal) != "datetime"
            || !stopVal.isObject() || numkit::objects::classNameRef(stopVal) != "datetime")
            throw Error("numkit:datetime:InvalidColonEndpoints: Colon endpoints must be datetimes.");
        const keel::f64 startSd = dtElem(startVal, 0u)->serialDay;
        const keel::f64 stopSd = dtElem(stopVal, 0u)->serialDay;
        const auto *p0 = dtElem(startVal, 0u);
        keel::Array<keel::f64> sds(mr);
        constexpr keel::f64 kTol = 1e-9 / keel::kSecondsPerDay;
        if (args.size() == 3u && args[1].isObject() && numkit::objects::classNameRef(args[1]) == "calendarDuration") {
            const auto *cp = calElem(args[1], 0u);
            const keel::f64 approxStep = keel::as<keel::f64>(cp->months) * 30.0
                                       + keel::as<keel::f64>(cp->days)
                                       + cp->seconds / keel::kSecondsPerDay;
            if (approxStep == 0.0)
                throw Error("numkit:datetime:ZeroColonStep: Colon step cannot be zero.");
            for (keel::i64 k = 0; k < 100000; ++k) {
                const keel::f64 cur = addCalendarMonths(startSd, cp->months * k, cp->days * k,
                                                        cp->seconds * keel::as<keel::f64>(k));
                if ((approxStep > 0.0 && cur > stopSd + kTol) || (approxStep < 0.0 && cur < stopSd - kTol))
                    break;
                sds.push_back(cur);
            }
        } else {
            keel::f64 stepDays = 1.0;
            if (args.size() == 3u) {
                if (args[1].isObject() && numkit::objects::classNameRef(args[1]) == "duration")
                    stepDays = durElem(args[1], 0u)->seconds / keel::kSecondsPerDay;
                else if (args[1].isNumeric())
                    stepDays = args[1].toScalar();
                else
                    throw Error("numkit:datetime:InvalidColonStep: Unsupported colon step type.");
            }
            if (stepDays == 0.0)
                throw Error("numkit:datetime:ZeroColonStep: Colon step cannot be zero.");
            for (keel::i64 k = 0; k < 100000; ++k) {
                const keel::f64 cur = startSd + keel::as<keel::f64>(k) * stepDays;
                if ((stepDays > 0.0 && cur > stopSd + kTol) || (stepDays < 0.0 && cur < stopSd - kTol))
                    break;
                sds.push_back(cur);
            }
        }
        outs[0] = makeDatetimeArray(Dims(1u, sds.size()), sds.as_ref(),
                                    p0 ? p0->format.as_ref() : keel::StringRef(""),
                                    p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
    });

    dt.dispText = [](const Value &self) -> keel::String {
        const keel::usize R = self.dims().rows(), C = self.dims().cols();
        keel::String os;
        if (R * C == 0u) {
            keel::format_into(os, "  {}\xC3\x97{} empty datetime array\n", R, C);
            return os;
        }
        const bool anyTime = hasNonZeroTime(self);
        if (R * C > 1u) keel::format_into(os, "  {}\xC3\x97{} datetime array\n\n", R, C);
        else os.append("  datetime\n\n");
        for (keel::usize r = 0u; r < R; ++r) {
            os.append("   ");
            for (keel::usize c = 0u; c < C; ++c) {
                const auto *p = dtElem(self, c * R + r);
                os.push_back(' ');
                os.append(formatDateTimeElem(
                    p ? p->serialDay : keel::kNaN,
                    p ? p->format.as_ref() : keel::StringRef(""), anyTime).as_ref());
                if (c + 1u < C) os.append("   ");
            }
            os.push_back('\n');
        }
        return os;
    };
}

void registerDatetimeClass(PluginContext &ctx)
{
    keel::Allocator *clsAlloc = ctx.allocator() ? ctx.allocator() : keel::default_allocator();
    BuiltinClass dt;
    dt.name = keel::String("datetime", clsAlloc);
    dt.isHandle = false;
    attachDatetimeCtorAndProps(dt, clsAlloc);
    attachDatetimeSetMethods(dt, clsAlloc);
    attachDatetimeOpsAndMethods(dt, clsAlloc);
    ctx.registerClass(keel::move(dt));
}

} // namespace numkit::time::detail
