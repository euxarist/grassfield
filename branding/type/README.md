# Grassfield Sans and Grassfield Mono: the sources

The typefaces of Grassfield (ADR-0121, `docs/design-system.md` section 5). `ui/Grassfield/Ui/fonts/` holds the twelve files that ship;
this folder holds what draws them.

| Path | What it is |
|---|---|
| `source/draw.py`, `kit.py`, `ext.py` | the Latin, Greek and Cyrillic letters, as outlines at each master |
| `source/ital.py` | what the italic changes |
| `source/make.py` | Grassfield Sans, upright and italic: the masters, the features, the variable file |
| `source/heb/`, `source/arab/` | Hebrew and Arabic |
| `source/mono/` | Grassfield Mono |
| `source/kerning.py` | the kerning written in classes: 200 KB instead of 700, at most 18 thousandths of an em away from the drawn value |
| `source/finish.py` | the last step: two files per style, the names, the copyright and the licence |
| `source/ufo.py` | the same letters as UFO files, for a type designer's editor |
| `build.sh`, `requirements.txt` | the build |
| `fonts.sha256` | the record of the shipped files, checked by `tests/ci/type_files.py` |

## Changing a letter

1. `python3 -m venv DIR && DIR/bin/pip install --require-hashes --only-binary :all: -r branding/type/requirements.txt`
2. Change the drawing, then `PYTHON=DIR/bin/python branding/type/build.sh OUT` (four cores, some fifteen minutes; the result is the
   same, byte for byte, on every run).
3. Copy the `.ttf` of `OUT` to `ui/Grassfield/Ui/fonts/`, then `python3 -I tests/ci/type_files.py --record`.
4. Raise the version in `source/finish.py` when the files are released.

## What is checked, and what is not

`tests/ci/type_files.py`, in the logic layer of `just test`: the files are the recorded ones, their names, version, weights, optical sizes, copyright and licence, and the characters they must
have. `source/kerning.py` measures how far its classes are from the drawn values. The interface's own tests hold the widths, the line heights and the clock's fixed digits.

The record says that a file did not change without its line in `fonts.sha256`. It does not say that the file comes from these sources: whoever changes one can change the other. So a pull
request that changes a font file is built again by its reader (`build.sh`), who compares the hashes.

No program judges a drawing. No type designer outside the project and no native reader of Hebrew, Arabic, Greek or Cyrillic has reviewed the letters yet.

## Why two files per style

Qt Quick draws a false bold over a variable file that is asked for a weight of 700 or more, and a program that knows nothing of
variable fonts finds only the default weight of a file. So each style is one file from 100 to 699, whose default is Regular, and one
from 700 up, whose default is Bold.

## Licence

SIL Open Font License 1.1, no reserved font name: `ui/Grassfield/Ui/fonts/OFL.txt`. Every outline was drawn for Grassfield by the
programs of this folder; no other font's outlines or kerning were copied.
