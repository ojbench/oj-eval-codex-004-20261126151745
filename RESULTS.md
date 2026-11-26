# Validation and submissions

Implementation commit: `f65aa9a26f2adfc0fb6bdd049afea2eb4105a6f1`.

| Problem | Submission ID | Result | Score |
| --- | --- | --- | --- |
| 1075 | 879362 | Accepted | 100/100 |
| 1775 | 879365 | Accepted | 100/100 |

Two of eight shared attempts were used; six remain. No submissions were aborted.
Both judges confirmed the implementation commit above. No repository changes
or pushes were made while either submission was being evaluated.

Local validation passed:

- CMake build with GCC 13 and warnings enabled.
- Deterministic regression tests for permissions, nested sessions, ISBN changes,
  failed modification atomicity, keyword indexes, finance, and restart persistence.
- All 214 supplied inputs completed successfully in isolated temporary directories
  (smoke tests; expected-output files were not supplied).

Judge peak memory was 5,038,080 bytes for 1075 and 5,459,968 bytes for 1775.
Both evaluations used four data files, below the twenty-file limit.
