// Calendar and clock of the environment core: a local civil date plus seconds of the day, advanced by any (even hostile) step without drifting or overflowing. Days are counted from 1970-01-01
// (proleptic Gregorian, Howard Hinnant's algorithms), so month ends, leap years and year changes are exact integers; only the seconds of the day are a double. No Unreal types.
#pragma once

#include <cstdint>

namespace HtsEnv
{
	bool IsLeapYear(int Year);
	int DaysInMonth(int Year, int Month);
	/** Days since 1970-01-01 of a civil date (month 1-12, day 1-31 as given: callers clamp first). */
	int64_t DaysFromCivil(int Year, int Month, int Day);
	void CivilFromDays(int64_t Days, int& OutYear, int& OutMonth, int& OutDay);

	/** The largest single advance in seconds (a leap year): a huge or infinite step is cut to it, so nothing overflows. */
	constexpr double MaxAdvanceS = 366.0 * 86400.0;

	/** A local date and time of day. Default: 2026-10-26 12:00. */
	struct Clock
	{
		int64_t Day = 20752;          // days since 1970-01-01 of the local date
		double SecOfDay = 43200.0;    // [0, 86400)

		/** A clock at a civil date and an hour of the day (0-24). A month or day out of range is clamped to a real one, a NaN hour is noon. */
		static Clock FromDate(int Year, int Month, int DayOfMonth, double Hour = 12.0);

		/** Move forward by Seconds. A negative, NaN or infinite step is ignored (returns false); a step above MaxAdvanceS is cut to it. */
		bool Advance(double Seconds);
		/** Jump to a time of day on the same date; the hour is wrapped into [0, 24). */
		void SetHour(double Hour);

		void Civil(int& OutYear, int& OutMonth, int& OutDay) const;
		int Year() const;
		int Month() const;
		int DayOfMonth() const;
		/** 1-366 */
		int DayOfYear() const;
		double Hour() const { return SecOfDay / 3600.0; }
		/** Seconds since 1970-01-01 00:00 local. Precise to a microsecond for the next 100 years. */
		double AbsSeconds() const { return static_cast<double>(Day) * 86400.0 + SecOfDay; }
		static Clock FromAbsSeconds(double Seconds);
	};
}
