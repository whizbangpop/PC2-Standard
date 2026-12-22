# PC2-Standard

Official repository for all PC2 (Predictable Closed Caption) standards.

PC2 is a subtitle format in which speaker colours and on-screen positions follow fixed rules, so subtitles look the same in every player. Authors write a plain text `.pc2` file, and a compiler turns it into a `.pc2c` file for media players.

**Status:** 1.0, draft 1. Details may change before 1.0 is final.

## Contents

- [SPEC.md](SPEC.md): the specification
- [examples](examples): source files, with their compiled versions in [examples/compiled](examples/compiled)
- [tools/pc2.py](tools/pc2.py): reference compiler and decoder (Python 3, nothing to install)
- [tests](tests): tests for the compiler and examples

## Examples

| File | Shows |
| --- | --- |
| [01-minimal.pc2](examples/01-minimal.pc2) | The smallest useful file |
| [02-overlapping-speech.pc2](examples/02-overlapping-speech.pc2) | Two people speaking at once, stacking, sounds and optional details |
| [03-temporary-colours.pc2](examples/03-temporary-colours.pc2) | A key character given a different colour for one scene |
| [04-custom-regions.pc2](examples/04-custom-regions.pc2) | A custom region for a translated sign |
| [05-warnings.pc2](examples/05-warnings.pc2) | Every warning except W202, each explained in a comment |

## Using the compiler

```
python3 tools/pc2.py check examples/02-overlapping-speech.pc2
python3 tools/pc2.py compile examples/02-overlapping-speech.pc2 out.pc2c
python3 tools/pc2.py dump out.pc2c
```

Run the tests with `python3 -m unittest discover tests`.
