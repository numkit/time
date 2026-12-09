# numkit/time

[![License: 0BSD](https://img.shields.io/badge/License-0BSD-blue.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://en.wikipedia.org/wiki/C%2B%2B20)

Date, calendar, serial date number, `duration`, `calendarDuration`, and `datetime` / `NaT` module for **[NumKit](https://github.com/numkit/numkit)**, built on `numkit_value` and `numkit_sys`.

---

## SAST Tools

[![PVS-Studio](https://img.shields.io/badge/PVS--Studio-SAST%20Verified-01a8e5?style=for-the-badge)](https://pvs-studio.com/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source)

[PVS-Studio](https://pvs-studio.com/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static code analyzer for Enterprise (C, C++, C#, Go, and Java) and Web (JS and TS) development.

---

## Features

- **Clock & Timers (`include/numkit/time.hpp`)**: `clock`, `date`, `cputime`, `now`, `etime`.
- **Calendar & Serial Dates**: `weeknum`, `addtodate`, `datenum`, `weekday`, `juliandate`, `mjuliandate`, `eomday`, `calendar`, `datestr`, `datevec`, `yyyymmdd`.
- **Durations & Calendar Durations**: `duration`, `calendarDuration`, `seconds`, `milliseconds`, `minutes`, `hours`, `days`, `years`, `caldays`, `calweeks`, `calmonths`, `calquarters`, `calyears`, `isduration`, `iscalendarduration`.
- **Datetime & Missing Time**: `datetime`, `NaT`, `isdatetime`, `isnat`.

---

## Building & Testing

CMake target: `numkit_time` (alias `numkit::time`), test binary: `numkit_time_test` (`tests/cpp_api_test.cpp`).

```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

---

## License

This software is released under the **[BSD Zero Clause License (0BSD)](LICENSE)**.
