# Adding findings to this guide

The guide serves any project on this tablet. Add only general knowledge about what is fast, slow, broken or makes no difference on the device.

## Before writing
1. Read `K1-GUIDE.md`, this file and the topic file you will change.
2. Take findings from your project's notes, commits and profiles. Do not run new tests on the tablet unless asked.
3. If the folder is not under version control, copy it to a temporary place first.
4. Work alone. Two agents must not edit the guide at the same time.

## What belongs here
- Costs of the hardware, driver or Android 7.0, as comparisons ("X is slower than Y"), with the reason if known.
- Driver or Android bugs with their workaround.
- Things that were tested properly and make no difference on this device.
- Measuring methods and traps that apply to any project.

## What does not
- Project names, scenes, frame rates, milliseconds saved, settings, project file names or switches.
- Advice that fits only one project's design.
- "It did not help us" as proof that a technique is useless. The limit may have been elsewhere.

## How to write an entry
- Format: **what to do.** Why, in one or two short sentences. Exceptions. `evidence`.
- Put it in one topic file only. Detailed numbers go into `k1-reference.md`.
- Improve an existing entry instead of adding a second one.
- Labels: `measured` only for isolated K1Bench tests. `observed` for real use: direction, no number. `knowledge` if untested. Never raise a label to sound surer.
- Do not delete or overwrite a fact. If your finding contradicts one, leave it, add the conflict to section 4 of the reference (open items), and tell the user.
- Change the top rules in `K1-GUIDE.md` only if the finding outranks one of them. Keep that file under about 6 KB.

## Script rules (`tools/k1_lint.py`)
- Add a rule only if a text search finds the problem with few false alarms.
- The script is the only full list of rules. Do not copy it into the documents.
- Only `verified-log` and `source-cited` rules may use severity `error`.
- Run the script on a small example afterwards, and `--list-rules` to see the result.

## When done
Tell the user in plain language what you added, what you left out and why, any contradictions, and where the backup is. If there is nothing new and general, change nothing and say so.
