"""Run deterministic regressions and optional public-input smoke tests."""
import pathlib
import subprocess
import sys
import tempfile
import time

EXE = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "build/code").resolve()


def run(directory, commands):
    result = subprocess.run([EXE], input=commands, text=True, cwd=directory,
                            capture_output=True, timeout=10, check=True)
    assert not result.stderr, result.stderr
    return result.stdout


with tempfile.TemporaryDirectory() as directory:
    actual = run(directory, '''show
su root sjtu
show finance
useradd staff pw 3 Staff
select old
modify -name="Title" -author="Author" -keyword="one|two" -price=12.34
import 10 80.01
su staff
select old
modify -ISBN=new
logout
import 2 10.00
modify -name="Bad" -ISBN=new
show
buy new 3
show finance
show finance 1
show finance 0
show finance 4
show -keyword="one"
modify -keyword="one|one"
modify -price=1.234
show -keyword="one|two"
su staff wrong
su staff
delete root
logout
delete staff
quit
''')
    expected = ('Invalid\n+ 0.00 - 0.00\nInvalid\n'
                'new\tTitle\tAuthor\tone|two\t12.34\t12\n'
                '37.02\n+ 37.02 - 90.01\n+ 37.02 - 0.00\n\nInvalid\n'
                'new\tTitle\tAuthor\tone|two\t12.34\t9\n'
                'Invalid\nInvalid\nInvalid\nInvalid\nInvalid\n')
    assert actual == expected, (actual, expected)
    actual = run(directory, '''su staff pw
su root sjtu
show
show finance
import 1 1
select new
modify -keyword="three" -name="Changed"
show -keyword="one"
show -name="Title"
show -keyword="three"
passwd root sjtu changed
logout
su root sjtu
su root changed
exit
''')
    expected = ('Invalid\nnew\tTitle\tAuthor\tone|two\t12.34\t9\n'
                '+ 37.02 - 90.01\nInvalid\n\n\n'
                'new\tChanged\tAuthor\tthree\t12.34\t9\nInvalid\n')
    assert actual == expected, (actual, expected)

print("Regression tests passed (including restart persistence).")
if len(sys.argv) > 2:
    paths = sorted(pathlib.Path(sys.argv[2]).glob("*.in"))
    start = time.monotonic()
    slowest = (0, "")
    for path in paths:
        with tempfile.TemporaryDirectory() as directory:
            before = time.monotonic()
            run(directory, path.read_text())
            slowest = max(slowest, (time.monotonic() - before, path.name))
    print(f"Smoke tests passed: {len(paths)} inputs in {time.monotonic() - start:.2f}s; "
          f"slowest {slowest[1]} took {slowest[0]:.2f}s.")
