#include "World/Core/HtsEnvTime.h"

#include <cmath>

#include "World/Core/HtsEnvMath.h"

namespace HtsEnv
{
	bool IsLeapYear(int Year)
	{
		return (Year % 4 == 0 && Year % 100 != 0) || Year % 400 == 0;
	}

	int DaysInMonth(int Year, int Month)
	{
		static const int Days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		const int M = Month < 1 ? 1 : (Month > 12 ? 12 : Month);
		return M == 2 && IsLeapYear(Year) ? 29 : Days[M - 1];
	}

	int64_t DaysFromCivil(int Year, int Month, int Day)
	{
		const int64_t Y = static_cast<int64_t>(Year) - (Month <= 2 ? 1 : 0);
		const int64_t Era = (Y >= 0 ? Y : Y - 399) / 400;
		const int64_t Yoe = Y - Era * 400;
		const int64_t Doy = (153 * (Month + (Month > 2 ? -3 : 9)) + 2) / 5 + Day - 1;
		const int64_t Doe = Yoe * 365 + Yoe / 4 - Yoe / 100 + Doy;
		return Era * 146097 + Doe - 719468;
	}

	void CivilFromDays(int64_t Days, int& OutYear, int& OutMonth, int& OutDay)
	{
		const int64_t Z = Days + 719468;
		const int64_t Era = (Z >= 0 ? Z : Z - 146096) / 146097;
		const int64_t Doe = Z - Era * 146097;
		const int64_t Yoe = (Doe - Doe / 1460 + Doe / 36524 - Doe / 146096) / 365;
		const int64_t Y = Yoe + Era * 400;
		const int64_t Doy = Doe - (365 * Yoe + Yoe / 4 - Yoe / 100);
		const int64_t Mp = (5 * Doy + 2) / 153;
		OutDay = static_cast<int>(Doy - (153 * Mp + 2) / 5 + 1);
		OutMonth = static_cast<int>(Mp < 10 ? Mp + 3 : Mp - 9);
		OutYear = static_cast<int>(Y + (OutMonth <= 2 ? 1 : 0));
	}

	Clock Clock::FromDate(int Year, int Month, int DayOfMonthIn, double HourIn)
	{
		const int M = Month < 1 ? 1 : (Month > 12 ? 12 : Month);
		const int Dim = DaysInMonth(Year, M);
		const int D = DayOfMonthIn < 1 ? 1 : (DayOfMonthIn > Dim ? Dim : DayOfMonthIn);
		Clock C;
		C.Day = DaysFromCivil(Year, M, D);
		C.SetHour(Finite(HourIn, 12.0));
		return C;
	}

	bool Clock::Advance(double Seconds)
	{
		if (!(Seconds >= 0.0)) return false;   // negative and NaN
		const double S = Seconds > MaxAdvanceS ? MaxAdvanceS : Seconds;
		SecOfDay += S;
		const double Carry = std::floor(SecOfDay / 86400.0);
		Day += static_cast<int64_t>(Carry);
		SecOfDay -= Carry * 86400.0;
		if (SecOfDay < 0.0 || SecOfDay >= 86400.0) SecOfDay = 0.0;   // a rounding edge, never out of range
		return true;
	}

	void Clock::SetHour(double Hour)
	{
		const double H = Clamp(Finite(Hour, 12.0), -1e6, 1e6);
		const double Carry = std::floor(H / 24.0);
		Day += static_cast<int64_t>(Carry);
		SecOfDay = (H - Carry * 24.0) * 3600.0;
		if (SecOfDay < 0.0 || SecOfDay >= 86400.0) SecOfDay = 0.0;
	}

	void Clock::Civil(int& OutYear, int& OutMonth, int& OutDay) const { CivilFromDays(Day, OutYear, OutMonth, OutDay); }

	int Clock::Year() const { int Y, M, D; Civil(Y, M, D); return Y; }
	int Clock::Month() const { int Y, M, D; Civil(Y, M, D); return M; }
	int Clock::DayOfMonth() const { int Y, M, D; Civil(Y, M, D); return D; }
	int Clock::DayOfYear() const
	{
		int Y, M, D;
		Civil(Y, M, D);
		return static_cast<int>(Day - DaysFromCivil(Y, 1, 1)) + 1;
	}

	Clock Clock::FromAbsSeconds(double Seconds)
	{
		const double S = Clamp(Finite(Seconds, 0.0), -1e13, 1e13);
		const double Days = std::floor(S / 86400.0);
		Clock C;
		C.Day = static_cast<int64_t>(Days);
		C.SecOfDay = S - Days * 86400.0;
		if (C.SecOfDay < 0.0 || C.SecOfDay >= 86400.0) C.SecOfDay = 0.0;
		return C;
	}
}
