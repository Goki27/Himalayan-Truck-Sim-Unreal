// The job board, plain C++ (Docs/UI_SYSTEM.md, section jobs): jobs are made from the real data (what a place produces, what another place wants, the measured road between them), priced by the economy, and the same career, place and day always show the same board.
// A job says what the player needs: the licence, a truck body and the load; CheckJob tells why a given truck cannot take it (the "your truck can / cannot" chip of the board). Filter and sort work with Hindi and English names.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Jobs/Core/HtsJobsPay.h"

namespace HtsJobs
{
	struct JobRequest
	{
		std::string Origin;                 // place id: where the player is
		int Day = 0;                        // game day: the board changes every day
		uint64_t Seed = 1;                  // the career's seed
		int Licence = 1;
		std::vector<std::string> TruckIds;  // the trucks the player can use now
		std::string PresetId = "normal";
		int Count = 8;                      // jobs wanted (at most 24)
		JobKind Kind = JobKind::Company;
	};

	struct Job
	{
		std::string Id;                     // "j<day>-<origin>-<n>"
		std::string CargoId, From, To;
		double Km = 0.0, ClimbUpM = 0.0, ClimbDownM = 0.0, MaxGradePct = 0.0;
		double WeightT = 0.0;
		JobKind Kind = JobKind::Company;
		double Price = 0.0;                 // the freight price
		double Pay = 0.0;                   // what the driver is offered
		double DeadlineMin = 0.0;           // game minutes
		double LoadMin = 0.0;
		double HaulCost = 0.0;              // fuel at the reference price, wear and wages for this load (information; for the suggested truck)
		double FuelEstimateL = 0.0;
		int Licence = 1;
		bool bUrgent = false, bFragile = false, bHazard = false;
		std::string TruckId;                // a truck of the request that can take it ("" when none can)
		int ExpiresDay = 0;                 // the first day the job is gone
	};

	/** The jobs of a place and a day, at most Count, no two to the same place with the same cargo, best paying first. Unknown origin, an origin with no routes or no cargo, or no trucks: an empty board. */
	std::vector<Job> GenerateJobs(const JobData& Data, const JobRequest& Req);

	/** Why this truck cannot take the job, as the text keys of the UI: "job.licence_needed", "job.truck_needed", "job.too_heavy"; empty = it can. A null truck gives "job.truck_needed". */
	std::vector<std::string> CheckJob(const JobData& Data, const Job& J, const TruckDef* Truck, int PlayerLicence);

	enum class SortKey : int { Pay, PayPerKm, Distance, Deadline, Weight };

	struct JobFilter
	{
		std::string Destination;            // typed text: matches a place name in Hindi or English (any word starts with it, case-insensitive for Latin letters)
		std::string CargoClass;             // "" = any
		bool bUrgentOnly = false, bFragileOnly = false, bHazardOnly = false;
		double MaxKm = 0.0;                 // 0 = no limit
	};

	std::vector<Job> FilterJobs(const JobData& Data, const std::vector<Job>& Jobs, const JobFilter& F);
	void SortJobs(std::vector<Job>& Jobs, SortKey Key, bool bAscending);
	/** True when any word of the text starts with the typed text (Latin letters compared without case, everything else byte for byte); an empty needle matches everything. */
	bool TypeAheadMatches(const std::string& Text, const std::string& Typed);
}
