#!/bin/bash
# Pre-ship audit of a PACKAGED game folder (Docs/SECURITY_POLICY.md, item 4 and the pre-ship checklist). Bash only, no network, reads the folder and writes nothing.
#   usage: bash Tools/ship/ship_audit.sh <packaged folder> [brand_words.txt]
#   exit 0 = nothing found, 1 = findings (each line starts with FAIL), 2 = bad call (no folder, empty folder, no word list)
# Checks, in this order:
#   NAME    a file or folder that must not ship: ue_drive_args*, traffic_test_args*, *.pdb, HtsDev*, claude_temp, a test map (*.umap with Test/Sandbox/Debug/Proof in its name),
#           an editor module (UnrealEditor*, *Editor*.dll) or an editor-only plugin (MCP, the toolsets, Python, the world generator ...)
#   MODULES a *.modules file that lists a module whose name holds "Editor"
#   STRING  a forbidden text inside any file (the game binary included; UTF-16 strings are found too, the NUL bytes are dropped before the search):
#           the test-argument names, the studio's folder, the studio's account, "HtsDev"
#   BRAND   a brand word (Tests/VehicleCore/data/brand_words.txt, same rule as Test_Brands.cpp: whole runs of letters and their camel-case parts, "pending:" texts allowed) in a
#           file name, in the asset paths found inside .pak/.utoc/.exe/.dll files, or anywhere in a loose text file (json txt csv tsv ini md xml)
# Not covered: the contents of compressed archives (.ucas, .ubulk) and of cooked assets inside a compressed .pak; only their names (the .utoc / .pak index) are read. Never run on a real package yet
# (none exists): the engine's own strings may need a tuned token list at the first run.
LC_ALL=C
export LC_ALL

PKG="${1:-}"
HERE="$(cd "$(dirname "$0")" && pwd)"
WORDS="${2:-$HERE/../../Tests/VehicleCore/data/brand_words.txt}"
[ -n "$PKG" ] && [ -d "$PKG" ] || { echo "usage: ship_audit.sh <packaged folder> [brand_words.txt]"; exit 2; }
[ -f "$WORDS" ] || { echo "ship_audit: the brand word list $WORDS does not exist"; exit 2; }
PKG="${PKG%/}"

Findings=0
Files=0
Bytes=0
Fail() { echo "FAIL [$1] $2"; Findings=$((Findings + 1)); }

Tmp="$(mktemp -d "${TMPDIR:-/tmp}/ship_audit.XXXXXX")" || exit 2
trap 'rm -rf "$Tmp"' EXIT

# ---- word lists
printf '%s\n' ue_drive_args traffic_test_args HtsDirectDrive HtsLang claude_temp HimalayanTruckSim_UE GS119577 HtsDev ModelContextProtocol UnrealEditor- > "$Tmp/tokens_all.txt"
grep -v -e ModelContextProtocol -e UnrealEditor- "$Tmp/tokens_all.txt" > "$Tmp/tokens_project.txt"        # .uproject names the editor plugins (with TargetAllowList Editor): not a finding there

tr -d '\r' < "$WORDS" | grep -v -e '^[[:space:]]*#' -e '^[[:space:]]*$' -e '^pending:' | tr 'A-Z' 'a-z' | sed 's/^[[:space:]]*//; s/[[:space:]]*$//' > "$Tmp/brand.txt"
tr -d '\r' < "$WORDS" | grep '^pending:' | sed 's/^pending:[[:space:]]*//; s/  #.*$//; s/[[:space:]]*$//' | grep -v '^$' > "$Tmp/pending.txt"

# the brand words of a text on stdin (or of the files named): pending texts taken out first, then every run of letters and the camel-case parts of the runs, as in Test_Brands.cpp
cat > "$Tmp/brand.awk" <<'AWK'
BEGIN { while ((getline w < WORDS) > 0) B[w] = 1; while ((getline p < PENDING) > 0) P[++np] = p }
function Check(run,   low, n, i, start, didsplit, part) {
	low = tolower(run); if (low in B) H[low] = 1
	n = length(run); start = 1; didsplit = 0
	for (i = 2; i < n; i++)
		if (substr(run, i - 1, 1) ~ /[a-z]/ && substr(run, i, 1) ~ /[A-Z]/ && substr(run, i + 1, 1) ~ /[a-z]/) {
			part = tolower(substr(run, start, i - start)); if (part in B) H[part] = 1
			start = i; didsplit = 1
		}
	if (didsplit) { part = tolower(substr(run, start)); if (part in B) H[part] = 1 }
}
{
	line = $0
	for (i = 1; i <= np; i++) while ((k = index(line, P[i])) > 0) line = substr(line, 1, k - 1) substr(line, k + length(P[i]))
	while (match(line, /[A-Za-z]+/)) { Check(substr(line, RSTART, RLENGTH)); line = substr(line, RSTART + RLENGTH) }
}
END { for (w in H) printf "%s ", w }
AWK
BrandHits() { awk -v WORDS="$Tmp/brand.txt" -v PENDING="$Tmp/pending.txt" -f "$Tmp/brand.awk" "$@"; }

# ---- the folder
count=$(find "$PKG" -type f | wc -l)
[ "$count" -gt 0 ] || { echo "ship_audit: $PKG holds no file"; exit 2; }

while IFS= read -r -d '' Rec; do
	Size="${Rec%%$'\t'*}"
	Rel="${Rec#*$'\t'}"
	Low="${Rel,,}"
	Base="${Low##*/}"
	F="$PKG/$Rel"
	Files=$((Files + 1))
	Bytes=$((Bytes + Size))

	# NAME
	case "$Base" in
		ue_drive_args*|traffic_test_args*) Fail NAME "$Rel (a test argument file)";;
		*.pdb) Fail NAME "$Rel (debug symbols)";;
		htsdev*) Fail NAME "$Rel (the private dev copy)";;
		unrealeditor*|*editor*.dll|*editor*.exe) Fail NAME "$Rel (an editor module)";;
		*test*.umap|*sandbox*.umap|*debug*.umap|*proof*.umap) Fail NAME "$Rel (a test map)";;
	esac
	case "/$Low" in
		*/claude_temp/*) Fail NAME "$Rel (the studio's scratch folder)";;
		*modelcontextprotocol*|*toolset*|*pythonscriptplugin*|*editorscriptingutilities*|*movierenderpipeline*|*modelingtools*|*htsworldgen*|*htsroads*|*/takes/*) Fail NAME "$Rel (an editor-only plugin)";;
	esac

	# MODULES
	case "$Base" in
		*.modules)
			Mods="$(grep -a -i -o '"[A-Za-z0-9_]*Editor[A-Za-z0-9_]*"' "$F" | sort -u)"
			while IFS= read -r M; do [ -z "$M" ] || Fail MODULES "$Rel lists the editor module $M"; done <<< "$Mods";;
	esac

	# STRING and BRAND (the compressed bulk data is skipped)
	case "$Base" in
		*.ucas|*.ubulk|*.uptnl|*.png|*.jpg|*.jpeg|*.tga|*.dds|*.wav|*.ogg|*.mp4|*.bik) continue;;
	esac
	case "$Base" in *.uproject|*.uplugin) T="$Tmp/tokens_project.txt";; *) T="$Tmp/tokens_all.txt";; esac
	Hit="$(tr -d '\000' < "$F" | grep -a -o -i -F -f "$T" | sort -u)"
	[ -z "$Hit" ] || Fail STRING "$Rel holds: ${Hit//$'\n'/ }"

	Hit="$(printf '%s\n' "$Rel" | BrandHits)"
	[ -z "$Hit" ] || Fail BRAND "$Rel (in its name): $Hit"
	case "$Base" in
		*.json|*.txt|*.csv|*.tsv|*.ini|*.md|*.xml)
			Hit="$(BrandHits "$F")"
			[ -z "$Hit" ] || Fail BRAND "$Rel (in its text): $Hit";;
		*.pak|*.utoc|*.exe|*.dll)
			Hit="$(tr -d '\000' < "$F" | grep -a -o -E '[A-Za-z0-9_.-]+(/[A-Za-z0-9_.-]+){2,}' | grep -E 'HimalayanTruckSim|/Game/' | BrandHits)"
			[ -z "$Hit" ] || Fail BRAND "$Rel (in the asset paths it holds): $Hit";;
	esac
done < <(cd "$PKG" && find . -type f -printf '%s\t%P\0')

# a folder named like a forbidden thing, with no file in it that says so
while IFS= read -r -d '' D; do
	Rel="${D#"$PKG"/}"
	case "/$(printf '%s' "$Rel" | tr 'A-Z' 'a-z')/" in */claude_temp/*) ;; *) continue;; esac
	[ -n "$(find "$D" -type f -print -quit)" ] || Fail NAME "$Rel (the studio's scratch folder, empty)"
done < <(find "$PKG" -type d -print0)

echo "ship_audit: $Files files, $Bytes bytes read in $PKG; $Findings finding(s)"
[ "$Findings" -eq 0 ]
