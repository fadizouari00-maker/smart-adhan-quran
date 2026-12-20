#pragma once

#include <Arduino.h>
#include <math.h>
#include <time.h>

// Offline astronomical prayer times calculator (PrayTimes / Jean Meeus algorithm)
// Zero dynamic memory allocation, zero HTTPS calls — ideal for ESP32-C3!

struct DailyPrayerTimes {
    int year = 0;
    int month = 0;
    int day = 0;
    int minutes[5] = {330, 740, 930, 1050, 1140};  // Fajr, Dhuhr, Asr, Maghrib, Isha (minutes since 00:00)
    bool valid = false;

    static const char* nameOf(int idx) {
        static constexpr const char* NAMES[5] = {"Fajr", "Dhuhr", "Asr", "Maghrib", "Isha"};
        return (idx >= 0 && idx < 5) ? NAMES[idx] : "Fajr";
    }

    static String formatMinutes(int totalMin) {
        int m = ((totalMin % 1440) + 1440) % 1440;
        char buf[8];
        snprintf(buf, sizeof(buf), "%02d:%02d", m / 60, m % 60);
        return String(buf);
    }
};

class PrayerTimesCalc {
public:
    static void compute(int year, int month, int day,
                        double lat, double lng, double tzOffset,
                        const String& method,
                        DailyPrayerTimes& out) {
        double fajrAngle = 18.0;
        double ishaAngle = 18.0;
        bool ishaIsMinutes = false;
        double ishaMinutes = 90.0;

        if (method == "MWL") {
            fajrAngle = 18.0; ishaAngle = 17.0;
        } else if (method == "EGYPT") {
            fajrAngle = 19.5; ishaAngle = 17.5;
        } else if (method == "ISNA") {
            fajrAngle = 15.0; ishaAngle = 15.0;
        } else if (method == "MAKKAH") {
            fajrAngle = 18.5; ishaIsMinutes = true; ishaMinutes = 90.0;
        } else {
            // TUNISIA (Official Ministry of Religious Affairs: 18 deg Fajr / 18 deg Isha)
            fajrAngle = 18.0; ishaAngle = 18.0;
        }

        const double jDate = julianDate(year, month, day) - lng / (15.0 * 24.0);

        // Initial fractional day guesses
        double tFajr    = 5.0  / 24.0;
        double tDhuhr   = 12.0 / 24.0;
        double tAsr     = 13.0 / 24.0;
        double tMaghrib = 18.0 / 24.0;
        double tIsha    = 18.0 / 24.0;

        // 2 iterations give < 1 second astronomical precision
        for (int iter = 0; iter < 2; ++iter) {
            const double fajrH    = sunAngleTime(jDate + tFajr, lat, fajrAngle, /*ccw=*/true);
            const double dhuhrH   = midDay(jDate + tDhuhr);
            const double asrH     = asrTime(jDate + tAsr, lat, 1.0);  // Standard Shafi'i/Maliki (Tunisia = Maliki)
            const double maghribH = sunAngleTime(jDate + tMaghrib, lat, 0.833, /*ccw=*/false);
            const double ishaH    = ishaIsMinutes
                                        ? (maghribH + ishaMinutes / 60.0)
                                        : sunAngleTime(jDate + tIsha, lat, ishaAngle, /*ccw=*/false);

            tFajr    = fajrH    / 24.0;
            tDhuhr   = dhuhrH   / 24.0;
            tAsr     = asrH     / 24.0;
            tMaghrib = maghribH / 24.0;
            tIsha    = ishaH    / 24.0;
        }

        const double adjust = tzOffset - lng / 15.0;
        const double hours[5] = {
            fixHour(tFajr * 24.0 + adjust),
            fixHour(tDhuhr * 24.0 + adjust) + (2.0 / 60.0),  // +2 min safety for Dhuhr (zawal)
            fixHour(tAsr * 24.0 + adjust),
            fixHour(tMaghrib * 24.0 + adjust) + (1.0 / 60.0),
            fixHour(tIsha * 24.0 + adjust)
        };

        out.year = year;
        out.month = month;
        out.day = day;
        for (int i = 0; i < 5; ++i) {
            out.minutes[i] = static_cast<int>(round(hours[i] * 60.0)) % 1440;
            if (out.minutes[i] < 0) out.minutes[i] += 1440;
        }
        out.valid = true;
    }

    // Returns next prayer index (0..4) and seconds until it starts
    static void getNextPrayer(const DailyPrayerTimes& pt, int nowSecOfDay,
                              int& outNextIdx, int& outCountdownSec) {
        for (int i = 0; i < 5; ++i) {
            const int pSec = pt.minutes[i] * 60;
            if (pSec > nowSecOfDay) {
                outNextIdx = i;
                outCountdownSec = pSec - nowSecOfDay;
                return;
            }
        }
        // After Isha -> next prayer is tomorrow's Fajr
        outNextIdx = 0;
        outCountdownSec = (86400 - nowSecOfDay) + pt.minutes[0] * 60;
    }

    // Returns true if nowSecOfDay falls in [prayer - prePauseMin, prayer + pauseDurationMin)
    static bool isInAdhanPause(const DailyPrayerTimes& pt, int nowSecOfDay,
                               int prePauseMin, int pauseDurationMin,
                               int& outPrayerIdx, int& outRemainingSec) {
        if (!pt.valid) return false;
        const int preSec = prePauseMin * 60;
        const int durSec = pauseDurationMin * 60;

        for (int i = 0; i < 5; ++i) {
            const int pSec = pt.minutes[i] * 60;
            const int startSec = pSec - preSec;
            const int endSec   = pSec + durSec;
            if (nowSecOfDay >= startSec && nowSecOfDay < endSec) {
                outPrayerIdx = i;
                outRemainingSec = endSec - nowSecOfDay;
                return true;
            }
        }
        return false;
    }

private:
    static double dtr(double d) { return d * M_PI / 180.0; }
    static double rtd(double r) { return r * 180.0 / M_PI; }
    static double dsin(double d) { return sin(dtr(d)); }
    static double dcos(double d) { return cos(dtr(d)); }
    static double dtan(double d) { return tan(dtr(d)); }
    static double darcsin(double x) { return rtd(asin(fmax(-1.0, fmin(1.0, x)))); }
    static double darccos(double x) { return rtd(acos(fmax(-1.0, fmin(1.0, x)))); }
    static double darctan2(double y, double x) { return rtd(atan2(y, x)); }
    static double darccot(double x) { return rtd(atan(1.0 / x)); }

    static double fixAngle(double a) {
        a = fmod(a, 360.0);
        return (a < 0.0) ? (a + 360.0) : a;
    }

    static double fixHour(double h) {
        h = fmod(h, 24.0);
        return (h < 0.0) ? (h + 24.0) : h;
    }

    static double julianDate(int y, int m, int d) {
        if (m <= 2) {
            y -= 1;
            m += 12;
        }
        const double A = floor(y / 100.0);
        const double B = 2.0 - A + floor(A / 4.0);
        return floor(365.25 * (y + 4716)) + floor(30.6001 * (m + 1)) + d + B - 1524.5;
    }

    static void sunPosition(double jd, double& decl, double& eqt) {
        const double D = jd - 2451545.0;
        const double g = fixAngle(357.529 + 0.98560028 * D);
        const double q = fixAngle(280.459 + 0.98564736 * D);
        const double L = fixAngle(q + 1.915 * dsin(g) + 0.020 * dsin(2.0 * g));
        const double e = 23.439 - 0.00000036 * D;
        const double RA = darctan2(dcos(e) * dsin(L), dcos(L)) / 15.0;
        eqt = q / 15.0 - fixHour(RA);
        decl = darcsin(dsin(e) * dsin(L));
    }

    static double midDay(double jd) {
        double decl = 0.0, eqt = 0.0;
        sunPosition(jd, decl, eqt);
        return fixHour(12.0 - eqt);
    }

    static double sunAngleTime(double jd, double lat, double angle, bool ccw) {
        double decl = 0.0, eqt = 0.0;
        sunPosition(jd, decl, eqt);
        const double noon = fixHour(12.0 - eqt);
        const double num = -dsin(angle) - dsin(decl) * dsin(lat);
        const double den = dcos(decl) * dcos(lat);
        const double t = darccos(num / den) / 15.0;
        return noon + (ccw ? -t : t);
    }

    static double asrTime(double jd, double lat, double factor) {
        double decl = 0.0, eqt = 0.0;
        sunPosition(jd, decl, eqt);
        const double angle = -darccot(factor + dtan(fabs(lat - decl)));
        return sunAngleTime(jd, lat, angle, /*ccw=*/false);
    }
};
