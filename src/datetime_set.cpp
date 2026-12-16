// src/datetime_set.cpp
// datetime sorting, extrema, flip, unique, intersect, and ismember methods.

#include "time_internal.hpp"
#include <numkit/value/object.hpp>
#include <keel/array.h>

namespace numkit::time::detail {

namespace {

void addDtMinMaxMethod(BuiltinClass &dt, keel::Allocator *clsAlloc, keel::StringRef mname, bool isMax)
{
    dt.methods.put(keel::String(mname, clsAlloc),
                   [isMax](Value &self, keel::ArrayRef<Value>, keel::usize nargout,
                           keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = numkit::objects::count(self);
        if (n == 0u) {
            outs[0] = self;
            return;
        }
        keel::usize bestIdx = 0u;
        keel::f64 bestVal = dtElem(self, 0u)->serialDay;
        for (keel::usize i = 1u; i < n; ++i) {
            const keel::f64 v = dtElem(self, i)->serialDay;
            if (keel::is_nan(v))
                continue;
            if (keel::is_nan(bestVal) || (isMax ? (v > bestVal) : (v < bestVal))) {
                bestVal = v;
                bestIdx = i;
            }
        }
        const auto *p0 = dtElem(self, 0u);
        outs[0] = makeDatetimeScalar(bestVal,
                                     p0 ? p0->format.as_ref() : keel::StringRef(""),
                                     p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
        if (nargout >= 2u)
            outs[1] = Value::scalar(keel::as<keel::f64>(bestIdx + 1u), mr);
    });
}

Value flipDatetimeMatrix(const Value &self, bool vertical, keel::Allocator *mr)
{
    const keel::usize R = self.dims().rows(), C = self.dims().cols();
    keel::Array<keel::f64> sds(mr);
    sds.resize(R * C);
    for (keel::usize c = 0u; c < C; ++c) {
        for (keel::usize r = 0u; r < R; ++r) {
            const keel::usize srcIdx = vertical ? (c * R + (R - 1u - r)) : ((C - 1u - c) * R + r);
            sds[c * R + r] = dtElem(self, srcIdx)->serialDay;
        }
    }
    const auto *p0 = dtElem(self, 0u);
    return makeDatetimeArray(self.dims(), sds.as_ref(),
                             p0 ? p0->format.as_ref() : keel::StringRef(""),
                             p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
}

} // namespace

void attachDatetimeSetMethods(BuiltinClass &dt, keel::Allocator *clsAlloc)
{
    dt.methods.put(keel::String("sort", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize nargout,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = numkit::objects::count(self);
        bool desc = false;
        if (!args.empty() && args[0].isText()) {
            keel::String dir = args[0].toString();
            dir.to_ascii_lower_in_place();
            desc = (dir == "descend");
        }
        keel::Array<keel::usize> order(mr);
        order.resize(n);
        for (keel::usize i = 0u; i < n; ++i) order[i] = i;
        keel::stable_sort(order.begin(), order.end(), [&](keel::usize a, keel::usize b) {
            const keel::f64 sa = dtElem(self, a)->serialDay;
            const keel::f64 sb = dtElem(self, b)->serialDay;
            if (keel::is_nan(sa)) return false;
            if (keel::is_nan(sb)) return true;
            return desc ? (sa > sb) : (sa < sb);
        });
        keel::Array<keel::f64> sds(mr);
        sds.resize(n);
        for (keel::usize i = 0u; i < n; ++i) sds[i] = dtElem(self, order[i])->serialDay;
        const auto *p0 = dtElem(self, 0u);
        outs[0] = makeDatetimeArray(self.dims(), sds.as_ref(),
                                    p0 ? p0->format.as_ref() : keel::StringRef(""),
                                    p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
        if (nargout >= 2u) {
            Value idx = self.dims().isEmpty()
                            ? Value::forDims(self.dims(), ValueType::DOUBLE, mr)
                            : Value::forDimsUninit(self.dims(), ValueType::DOUBLE, mr);
            for (keel::usize i = 0u; i < n; ++i)
                idx.dataMut<keel::f64>()[i] = keel::as<keel::f64>(order[i] + 1u);
            outs[1] = keel::move(idx);
        }
    });

    addDtMinMaxMethod(dt, clsAlloc, "min", false);
    addDtMinMaxMethod(dt, clsAlloc, "max", true);

    dt.methods.put(keel::String("flipud", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value>, keel::usize,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        outs[0] = flipDatetimeMatrix(self, true, allocOf(c));
    });
    dt.methods.put(keel::String("fliplr", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value>, keel::usize,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        outs[0] = flipDatetimeMatrix(self, false, allocOf(c));
    });
    dt.methods.put(keel::String("flip", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value>, keel::usize,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        outs[0] = flipDatetimeMatrix(self, self.dims().rows() > 1u, allocOf(c));
    });

    dt.methods.put(keel::String("unique", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize nargout,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = numkit::objects::count(self);
        bool stable = false;
        for (const auto &a : args) {
            if (a.isText()) {
                keel::String s = a.toString();
                s.to_ascii_lower_in_place();
                if (s == "stable") stable = true;
            }
        }
        constexpr keel::f64 kTol = 1e-9 / keel::kSecondsPerDay;
        keel::Array<keel::f64> uniqSds(mr);
        keel::Array<keel::usize> ia(mr), ic(mr);
        ic.assign(n, 0u);
        if (stable) {
            for (keel::usize i = 0u; i < n; ++i) {
                const keel::f64 sd = dtElem(self, i)->serialDay;
                keel::usize found = uniqSds.size();
                for (keel::usize u = 0u; u < uniqSds.size(); ++u) {
                    if (keel::abs(uniqSds[u] - sd) <= kTol) { found = u; break; }
                }
                if (found == uniqSds.size()) {
                    uniqSds.push_back(sd);
                    ia.push_back(i + 1u);
                }
                ic[i] = found + 1u;
            }
        } else {
            keel::Array<keel::usize> order(mr);
            order.resize(n);
            for (keel::usize i = 0u; i < n; ++i) order[i] = i;
            keel::stable_sort(order.begin(), order.end(), [&](keel::usize a, keel::usize b) {
                const keel::f64 sa = dtElem(self, a)->serialDay;
                const keel::f64 sb = dtElem(self, b)->serialDay;
                if (keel::is_nan(sa)) return false;
                if (keel::is_nan(sb)) return true;
                return sa < sb - kTol;
            });
            for (keel::usize k = 0u; k < n; ++k) {
                const keel::usize idx = order[k];
                const keel::f64 sd = dtElem(self, idx)->serialDay;
                if (uniqSds.empty() || keel::is_nan(sd) || keel::is_nan(uniqSds.back())
                    || keel::abs(sd - uniqSds.back()) > kTol) {
                    uniqSds.push_back(sd);
                    ia.push_back(idx + 1u);
                }
                ic[idx] = uniqSds.size();
            }
        }
        const auto *p0 = dtElem(self, 0u);
        const Dims outDims = (self.dims().rows() == 1u && self.dims().cols() > 1u)
                                 ? Dims(1u, uniqSds.size()) : Dims(uniqSds.size(), 1u);
        outs[0] = makeDatetimeArray(outDims, uniqSds.as_ref(),
                                    p0 ? p0->format.as_ref() : keel::StringRef(""),
                                    p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
        if (nargout >= 2u) {
            Value iaVal = Value::matrix(ia.size(), 1u, ValueType::DOUBLE, mr);
            for (keel::usize i = 0u; i < ia.size(); ++i)
                iaVal.dataMut<keel::f64>()[i] = keel::as<keel::f64>(ia[i]);
            outs[1] = keel::move(iaVal);
        }
        if (nargout >= 3u) {
            Value icVal = Value::matrix(n, 1u, ValueType::DOUBLE, mr);
            for (keel::usize i = 0u; i < n; ++i)
                icVal.dataMut<keel::f64>()[i] = keel::as<keel::f64>(ic[i]);
            outs[2] = keel::move(icVal);
        }
    });

    dt.methods.put(keel::String("intersect", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize nargout,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        if (args.empty() || !args[0].isObject() || numkit::objects::classNameRef(args[0]) != "datetime")
            throw Error("numkit:intersect:InvalidInput: Expected two datetime inputs.");
        auto *mr = allocOf(c);
        const Value &other = args[0];
        bool stable = false;
        for (keel::usize k = 1u; k < args.size(); ++k) {
            if (args[k].isText()) {
                keel::String s = args[k].toString();
                s.to_ascii_lower_in_place();
                if (s == "stable") stable = true;
            }
        }
        constexpr keel::f64 kTol = 1e-9 / keel::kSecondsPerDay;
        const keel::usize nA = numkit::objects::count(self), nB = numkit::objects::count(other);
        struct Item { keel::f64 sd; keel::usize ia; keel::usize ib; };
        keel::Array<Item> items(mr);
        for (keel::usize i = 0u; i < nA; ++i) {
            const keel::f64 sa = dtElem(self, i)->serialDay;
            if (keel::is_nan(sa)) continue;
            bool dup = false;
            for (const auto &it : items) {
                if (keel::abs(it.sd - sa) <= kTol) { dup = true; break; }
            }
            if (dup) continue;
            for (keel::usize j = 0u; j < nB; ++j) {
                const keel::f64 sb = dtElem(other, j)->serialDay;
                if (!keel::is_nan(sb) && keel::abs(sa - sb) <= kTol) {
                    items.push_back({sa, i + 1u, j + 1u});
                    break;
                }
            }
        }
        if (!stable) {
            keel::sort(items.begin(), items.end(), [&](const Item &a, const Item &b) {
                return a.sd < b.sd - kTol;
            });
        }
        keel::Array<keel::f64> sds(mr);
        sds.resize(items.size());
        for (keel::usize i = 0u; i < items.size(); ++i) sds[i] = items[i].sd;
        const auto *p0 = dtElem(self, 0u);
        const Dims outDims = (self.dims().rows() == 1u && self.dims().cols() > 1u
                              && other.dims().rows() == 1u && other.dims().cols() > 1u)
                                 ? Dims(1u, sds.size()) : Dims(sds.size(), 1u);
        outs[0] = makeDatetimeArray(outDims, sds.as_ref(),
                                    p0 ? p0->format.as_ref() : keel::StringRef(""),
                                    p0 ? p0->timeZone.as_ref() : keel::StringRef(""), mr);
        if (nargout >= 2u) {
            Value iaVal = Value::matrix(items.size(), 1u, ValueType::DOUBLE, mr);
            for (keel::usize i = 0u; i < items.size(); ++i)
                iaVal.dataMut<keel::f64>()[i] = keel::as<keel::f64>(items[i].ia);
            outs[1] = keel::move(iaVal);
        }
        if (nargout >= 3u) {
            Value ibVal = Value::matrix(items.size(), 1u, ValueType::DOUBLE, mr);
            for (keel::usize i = 0u; i < items.size(); ++i)
                ibVal.dataMut<keel::f64>()[i] = keel::as<keel::f64>(items[i].ib);
            outs[2] = keel::move(ibVal);
        }
    });

    dt.methods.put(keel::String("ismember", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize nargout,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        if (args.empty() || !args[0].isObject() || numkit::objects::classNameRef(args[0]) != "datetime")
            throw Error("numkit:ismember:InvalidInput: Expected two datetime inputs.");
        auto *mr = allocOf(c);
        const Value &other = args[0];
        constexpr keel::f64 kTol = 1e-9 / keel::kSecondsPerDay;
        const keel::usize nA = numkit::objects::count(self), nB = numkit::objects::count(other);
        Value lia = self.dims().isEmpty()
                        ? Value::forDims(self.dims(), ValueType::LOGICAL, mr)
                        : Value::forDimsUninit(self.dims(), ValueType::LOGICAL, mr);
        Value locb = self.dims().isEmpty()
                         ? Value::forDims(self.dims(), ValueType::DOUBLE, mr)
                         : Value::forDimsUninit(self.dims(), ValueType::DOUBLE, mr);
        for (keel::usize i = 0u; i < nA; ++i) {
            const keel::f64 sa = dtElem(self, i)->serialDay;
            keel::usize found = 0u;
            if (!keel::is_nan(sa)) {
                for (keel::usize j = 0u; j < nB; ++j) {
                    const keel::f64 sb = dtElem(other, j)->serialDay;
                    if (!keel::is_nan(sb) && keel::abs(sa - sb) <= kTol) { found = j + 1u; break; }
                }
            }
            lia.logicalSpanMut().data()[i] = (found > 0u) ? 1u : 0u;
            locb.dataMut<keel::f64>()[i] = keel::as<keel::f64>(found);
        }
        outs[0] = keel::move(lia);
        if (nargout >= 2u) outs[1] = keel::move(locb);
    });
}

} // namespace numkit::time::detail
