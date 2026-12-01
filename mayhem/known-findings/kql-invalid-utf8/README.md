# clp-s KQL parser aborts on a query that is not valid UTF-8

`clp_s::search::kql::parse_kql_expression` (`components/core/src/clp_s/search/kql/kql.cpp:500`)
builds `antlr4::ANTLRInputStream` from the query outside any `try`. ANTLR throws
`antlr4::IllegalArgumentException("UTF-8 string contains an illegal byte sequence")` when the query
has a byte sequence that is not valid UTF-8. The real caller, `clp-s s <archives> <query>`
(`clp_s/clp-s.cpp:791`), calls `parse_kql_expression()` with no `try`/`catch` (the `try` in
`main` covers only logger setup), so the process dies in `std::terminate` (SIGABRT).

Reproduce in the image:

    /mayhem/fuzz_kql-standalone /mayhem/mayhem/known-findings/kql-invalid-utf8/crash-kql-invalid-utf8
    # terminate called after throwing an instance of 'antlr4::IllegalArgumentException'
    #   what():  UTF-8 string contains an illegal byte sequence

or with the CLI: `clp-s s <archive-dir> $'level: \xff'`.

## Why `fuzz-kql` is not a Mayhem target

From the valid-UTF-8 seeds in `mayhem/fuzz_kql/testsuite`, libFuzzer reaches this abort after
15–40 executions in every local run, because nearly any byte mutation makes the query invalid UTF-8.
Mayhem run #1 failed with `libFuzzer target failed to fuzz for 5 iterations` (0 edges). The only
ways to get past it are catching the exception in the harness or dropping non-UTF-8 inputs. Both
hide an upstream crash, and `clp-s` has no UTF-8 precondition on its query to justify a filter.
So the target is dropped until upstream fixes the throw. The harness
(`mayhem/harnesses/fuzz_kql.cpp`) is still built as `/mayhem/fuzz_kql` and `/mayhem/fuzz_kql-standalone`
so the reproducer replays.
