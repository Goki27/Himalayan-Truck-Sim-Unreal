#pragma once

#include "CoreMinimal.h"

/**
 * Carriageway width of one road from its OSM tags, with its provenance (producer directive of 2026-10-29, Parts 2.3 and 5): the source value stays as it was mapped, the final value says
 * how it was reached. No floor, no widening for trucks or passing: a mapped 2.8 m lane stays 2.8 m. A road without a usable tag gets a class estimate that is labelled as one.
 *
 * Order: `width` (mapped carriageway width) -> `est_width` (the mapper's estimate) -> `lanes` x a lane width -> the class estimate. A tag that does not parse, or lies outside
 * [MinPlausibleM, MaxPlausibleM], is kept as the source value with a note and the next rule decides.
 */
namespace HtsRoadWidth
{
	enum class EMethod : uint8 { Tagged, TaggedEstimate, Lanes, ClassEstimate };
	enum class EConfidence : uint8 { High, Medium, Low };

	HTSWORLDGENCORE_API const TCHAR* MethodName(EMethod M);
	HTSWORLDGENCORE_API const TCHAR* ConfidenceName(EConfidence C);

	constexpr double MinPlausibleM = 1.5;      // below this a "width" is not a carriageway for motor vehicles (a footpath or a typo)
	constexpr double MaxPlausibleM = 40.0;     // above this it is an area, a typo or a unit mistake

	/** One road's width record. */
	struct HTSWORLDGENCORE_API FRecord
	{
		FString SourceKey;           // "width", "est_width", "lanes" or empty
		FString SourceValue;         // the tag value as mapped, untouched
		FString SourceUnit;          // "m", "ft", "ft+in", "cm" or "" (no unit given: metres by the OSM convention)
		FDateTime SourceTimestamp;   // the timestamp of the way version the tag came from (FDateTime() when unknown)
		EMethod Method = EMethod::ClassEstimate;
		EConfidence Confidence = EConfidence::Low;
		double FinalM = 0.0;
		FString Basis;               // the evidence the estimate rests on (a standard's clause) or the tag
		FString Note;                // rejected tags and why
	};

	/** Class estimate of the carriageway width for an OSM highway value (the _link suffix is ignored), with its basis. Returns false for a value that is no road for motor vehicles. */
	HTSWORLDGENCORE_API bool ClassEstimate(const FString& Highway, double& OutM, FString& OutBasis);

	/** Lane width used for `lanes` x width: 3.5 m per lane on a two-lane or wider road (IRC two-lane carriageway 7.0 m), 3.75 m for a single lane (IRC single-lane carriageway). */
	HTSWORLDGENCORE_API double LaneWidthM(int32 Lanes);

	/** A length tag value -> metres. Accepts "3.5", "3.5 m", "3,5", "350 cm", "12'", "12'6\"", "12 ft". Rejects ranges, lists, words, NaN, infinities, negative and zero values. */
	HTSWORLDGENCORE_API bool ParseLength(const FString& Value, double& OutM, FString& OutUnit);

	/** The record of one road. Tags: key -> value as mapped. */
	HTSWORLDGENCORE_API FRecord Resolve(const TMap<FString, FString>& Tags, const FDateTime& WayTimestamp);
}
