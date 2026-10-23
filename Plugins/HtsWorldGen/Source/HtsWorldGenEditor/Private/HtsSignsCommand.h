#pragma once

#include "CoreMinimal.h"

/**
 * The sign stage as one call (-Task=Signs and the -Signs switch of -Task=Generate): reads the PREPARED network and the carved ground at NetFile / GroundFile, takes everything else from Params
 * (see HtsSignsCommand.cpp) and writes signs_manifest.json, signs_instances.json, signs_cells.json, hindi_words.json, signs_unplaced.json and signs_report.json into OutDir. Returns the exit code (0: done).
 */
int32 HtsRunSignsStage(const FString& Params, const FString& NetFile, const FString& GroundFile, const FString& OutDir);

/** The acceptance tests SG01-SG10 of an existing signs_manifest.json on the network and ground given (-Task=Signs -Audit=<manifest>); 0: no critical test failed, 5: one did. */
int32 HtsAuditSignsStage(const FString& Params, const FString& ManifestFile, const FString& NetFile, const FString& GroundFile, const FString& OutDir);

/** The overhead gantries of the network at NetFile / GroundFile, planned against the roadside signs of ManifestFile (the sign stage of the SAME network); everything else from Params (see HtsSignsCommand.cpp). Returns the exit code (0: done). */
int32 HtsRunGantriesStage(const FString& Params, const FString& NetFile, const FString& GroundFile, const FString& OutDir, const FString& ManifestFile);
