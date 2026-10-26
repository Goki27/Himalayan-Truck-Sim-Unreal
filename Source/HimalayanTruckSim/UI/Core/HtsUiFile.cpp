#include "UI/Core/HtsUiFile.h"

#include <algorithm>

namespace HtsUi
{
	SaveResult SaveTextSafely(IFileSystem& Fs, const std::string& Path, const std::string& Text, int Keep, const TextValidator& Validate)
	{
		SaveResult R;
		Keep = std::clamp(Keep, 0, 2);
		const std::string Tmp = Path + ".tmp";

		// 1. the new text goes to a side file and is read back: a full disk or a lying drive is found here, before the old file is touched
		if (!Fs.Write(Tmp, Text))
		{
			Fs.Remove(Tmp);
			R.Error = "the new file could not be written (disk full or folder not writable)";
			return R;
		}
		std::string Back;
		if (!Fs.Read(Tmp, Back) || Back != Text)
		{
			Fs.Remove(Tmp);
			R.Error = "the new file was written wrongly (it does not read back the same)";
			return R;
		}

		// 2. the file that is there now becomes the newest backup, but only when it is itself a good file: a damaged one must never push a good backup out
		if (Keep > 0 && Fs.Exists(Path))
		{
			std::string Old;
			if (Fs.Read(Path, Old) && (!Validate || Validate(Old)))
			{
				const std::string Bak1 = Path + ".bak1", Bak2 = Path + ".bak2";
				if (Keep >= 2 && Fs.Exists(Bak1) && !Fs.Rename(Bak1, Bak2)) R.Warnings.push_back("the older backup could not be moved");
				if (!Fs.Write(Bak1, Old))
				{
					Fs.Remove(Bak1);   // never leave a half-written backup behind
					R.Warnings.push_back("the backup copy could not be written");
				}
			}
		}

		// 3. the swap: one rename that replaces the file, so it is never missing and never half written
		if (!Fs.Rename(Tmp, Path))
		{
			Fs.Remove(Tmp);
			R.Error = "the file is locked or cannot be replaced; the old one is unchanged";
			return R;
		}
		R.bOk = true;
		return R;
	}

	LoadResult LoadTextSafely(IFileSystem& Fs, const std::string& Path, const TextValidator& Validate, int Keep)
	{
		LoadResult R;
		Keep = std::clamp(Keep, 0, 2);
		struct Candidate
		{
			std::string Name;
			LoadSource Source;
		};
		std::vector<Candidate> List = { { Path, LoadSource::Main } };
		if (Keep >= 1) List.push_back({ Path + ".bak1", LoadSource::Backup1 });
		if (Keep >= 2) List.push_back({ Path + ".bak2", LoadSource::Backup2 });
		for (const Candidate& C : List)
		{
			if (!Fs.Exists(C.Name)) continue;
			std::string Text;
			if (!Fs.Read(C.Name, Text))
			{
				R.Notes.push_back(C.Name + " cannot be read");
				continue;
			}
			if (Validate && !Validate(Text))
			{
				R.Notes.push_back(C.Name + " is damaged");
				if (C.Source == LoadSource::Main) Fs.Write(Path + ".damaged", Text);   // kept for support; failing to keep it changes nothing
				continue;
			}
			R.bOk = true;
			R.Source = C.Source;
			R.Text = std::move(Text);
			return R;
		}
		return R;
	}
}
