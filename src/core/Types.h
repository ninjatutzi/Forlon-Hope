#pragma once
// Basic shared types for Forlon Hope.
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>

namespace fh {

using ProvinceId = int;
using CountryId = int;
using ArmyId = int;
using GeneralId = int;
constexpr int kNone = -1;

struct Color3 {
    uint8_t r = 0, g = 0, b = 0;
};

enum class UnitCategory : uint8_t { Infantry, Cavalry, Artillery };

inline const char* CategoryName(UnitCategory c) {
    switch (c) {
        case UnitCategory::Infantry: return "Infantry";
        case UnitCategory::Cavalry: return "Cavalry";
        case UnitCategory::Artillery: return "Artillery";
    }
    return "?";
}

// --- calendar ----------------------------------------------------------------
struct Date {
    int year = 1805, month = 1, day = 1;

    static int DaysInMonth(int m) {
        static const int d[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        return d[(m - 1) % 12];
    }
    // returns true if a new month started
    bool Advance() {
        if (++day > DaysInMonth(month)) {
            day = 1;
            if (++month > 12) { month = 1; ++year; }
            return true;
        }
        return false;
    }
    int Serial() const {  // days since year 0 (no leap years, game calendar)
        int s = year * 365 + day;
        for (int m = 1; m < month; ++m) s += DaysInMonth(m);
        return s;
    }
    static Date FromSerial(int s) {
        Date d;
        d.year = (s - 1) / 365;
        int rest = s - d.year * 365;
        d.month = 1;
        while (rest > DaysInMonth(d.month)) { rest -= DaysInMonth(d.month); ++d.month; }
        d.day = rest;
        return d;
    }
    std::string ToString() const {
        static const char* names[12] = {"January", "February", "March", "April", "May", "June", "July",
                                        "August", "September", "October", "November", "December"};
        char buf[48];
        std::snprintf(buf, sizeof buf, "%d %s %d", day, names[month - 1], year);
        return buf;
    }
    std::string Short() const {
        char buf[24];
        std::snprintf(buf, sizeof buf, "%02d.%02d.%d", day, month, year);
        return buf;
    }
    bool operator<(const Date& o) const { return Serial() < o.Serial(); }
    bool operator>=(const Date& o) const { return Serial() >= o.Serial(); }
    bool operator==(const Date& o) const { return year == o.year && month == o.month && day == o.day; }
};

}  // namespace fh
