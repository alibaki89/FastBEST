> Historical documentation for the complete research archive. Some paths and reproduction steps refer to files retained privately, not to this release preview. See [release scope](../../RELEASE_SCOPE.md).

# Repository packaging checks

- Core C++ tests: 400 random instances, 4,400 selection-order comparisons, 26,136 checks, zero failures (`make test-core`).
- Archived numerical claims: 118/118 available checks passed, three omitted-data checks skipped (`python3 paper/claims_check.py`).
- Python scripts: syntax parsed successfully.
- Full RE2-dependent tests and performance experiments were not rerun during packaging: RE2 source was unavailable and the external network was unreachable. The original measurements and internal review are retained.
- The supplied named PDF is retained; the LaTeX author/date fields were synchronized. No research results or proofs were changed.
- Plotting scripts no longer require a machine-local styling plugin. Historical shell scripts and comparison framework setup still require configuration.
- Empty benchmark stderr files were omitted from this release copy; the original research archive is unchanged.
