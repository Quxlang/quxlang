# Agent Guidelines

0. Do not attempt to edit this file, updates to this file may be done by humans only. AI must not edit philosophy/ unless asked.
1. Follow general code quality guidelines at https://gitlab.com/rpnx/rpnx-coding-standards when writing code.
2. Quxlang QXC is a fully deterministic, hermetic, and reproducible cross compiler, don't introduce any code that changes those properties.
3. (rule removed)
4. Please ensure that your code adheres to the Zero Overhead Principle. We generally prefer undefined behavior over runtime checks that introduce significant overhead.
5. Quxlang is usually built by running `csetup download` to get dependencies, then `cbuild -c Release` from the `misc/build` directory. If the tool is not installed, you can get it at https://gitlab.com/rpnx/cbuild-go, usual commands to download it is something like `go install gitlab.com/rpnx/cbuild-go/cmd/cbuild@preview && go install gitlab.com/rpnx/cbuild-go/cmd/csetup@preview`. If that doesn't work, try "latest" instead of "preview". CMake, Ninja, Git, and a C++ compiler are also required.
6. LLVM will take a long time to build, try not to use `cbuild clean` as that will delete the LLVM build directory. Instead when needed clear only Quxlang's build directories using `cbuild clean -t quxlang`.
7. `cbuild test` will run tests, but it will do so in many different build configurations, you might want to use `cbuild test -c Release` to just run Release configuration tests. It will auto-rebuild any changed targets. This is relatively slow, prefer targeted testing where possible.
8. Prefer not to add new GTEST cases in .cpp files if the same thing can be tested from a Quxlang STATIC_TEST, UNIT_TEST, or DUAL_TEST. Prefer DUAL_TEST unless you have a reason to use another kind of test.
9. It's recommended to do end-to-end validation by running qxc against the testbundle and then running the resulting test executable for the current OS/platform combination.
10. Compiling on Ubuntu probably wont work. Use a container like podman with an arch based image and you're more likely to get a working build. This will be fixed eventually.
11. The compiler is not allowed to generate any calls to lower-case named identifiers or arguments, except when provided those identifiers by user code.
12. If you are reading this repo not working on it, `.qxs` files in the testbundle subfolder are good examples of currently supported Quxlang code. Quxlang.dev also has examples with documentation although it's not always up to date. The information on the website is stored in `website/`.
13. Use a formal, technical, and declarative documentation style. Write complete grammatical sentences with explicit subjects, predicates, and conditions. Name the relevant language construct directly instead of addressing the reader. Avoid unessecary imperatives, second-person language, casual phrasing, sentence fragments, implied clauses, ambiguous pronouns, and unnecessary contrastive framing. Use conventional technical vocabulary consistently.
Overview pages are example-oriented. They introduce each feature through representative code, explain its purpose and typical applications, establish the relevant intuition, and summarize important performance or implementation tradeoffs. Overview pages omit exhaustive rules and minor edge cases.
Reference pages specify the complete technical contract. They document syntax, accepted forms, semantic constraints, type behavior, overload resolution, lifetime effects, failure conditions, target restrictions, implementation status, and relevant edge cases. Their structure and level of detail should resemble cppreference.
Both sections use the same formal technical voice. The sections differ by coverage and level of detail, rather than by tone.
14. The use of double-underscore in symbols, like `__BODY` is restricted to implementation detail identifiers that cannot be declared normally in user code. For example, an unnamed variable might be given the name `__VAR0` or `__VAR1`, or `__VTABLE` or `__BASE` might be used to implement inheritance.
15. (removed)
16. Optimize for readability, not for consistency with common practice. In particular, avoid unprouncable abbreviations like "file_mode::rusr" and instead prefer e.g. "file_mode::read_user" when porting APIs to Quxlang. Certain very common abbreviations may be allowed, like VTable, Ptr, etc. Ask if unsure. Existing usage of any particular abbreviation in the codebase doesn't establish that it should be used in new context, as much code predates this guideline.
17. Optimize keywords and function names etc. for readability not density and writability. Avoid short abbreviations. With AI, most code is no longer human written, so short abbreviations that make code harder to read and review are problematic, and long keywords do not pose issues for AI.
18. All new uses of PANIC must be manually approved by a human.
19. Style blocks:

```quxlang
::function FUNCTION(...)
{ // brace on own line for functions/etc
  IF (condition) { // open brace on same line for condition
    code();
  } // Closing brace on own line, even if only 1 statement
  
  IF (foo) {} // empty statement body allowed on same line
}

::empty FUNCTION()
{
} 
// Empty functions still require their own lines
```

Never:

```quxlang
IF (foo) { bar; } // same line body with 1+ statements is banned, regardless of type or content
::empty FUNCTION() {} // empty functions still need to put braces on own lines.
```

20. Keep tests focused on modified areas until the very end when your goal seems complete, if applicable to your changes, run `qxc check` on the whole test bundle or `qxc build` instead if you modified lowering/llvm codegen code. (qxc check only exercises the frontend).
21. 

Prefer: `LOOP VALUE(cycle SZ) FROM(0) UNTIL(cycles) DO`
Over: `LOOP VALUE(cycle) FROM(0 AS SZ) UNTIL(cycles) DO`

22. `qxc` currently has in-memory caching only, avoid generating many small separate bundles or running multiple different `qxc` commands to build different binaries that share code, prefer a single invocation of `qxc` configured to build multiple outputs, especially from the same target configuration. Exception: Low ram systems that OOM.
23. Don't introduce Rust-isms or Rust-adjacent terminology into the codebase. Prefer language in C++ style or Go style where C++ terminology isn't available. Using "borrow" for references is banned terminology.
24. Avoid new Python. Go is the preffered language for script-like utilities. Exception: llvm printers and other scripts that require python.
25. When adding new files, track them in git if they should be checked in, or add to .gitignore.
26. Generally avoid queries that take large containers as inputs or outputs where possible. Instead, prefer narrow and specific queries where possible. Avoid adding large numbers of data fields to queries, prefer multiple distinct and specific queries instead. Queries are generally memoized, so large inputs and output objects should be avoided where possible. Narrow and specific queries also helps with query calculation re-use, so avoid adding unessecary fields or data to inputs in order to maximize reuse potential.
27. STATIC_TEST/DUAL_TEST must not take over 100ms to execute. Anything that takes longer should be UNIT_TEST only.
28. Don't use the term "vector" and "scalar" to refer to values. Use "normal" and "SIMD" instead. "SIMDification" instead of "vectorization". We reserve "vector" for math library types, not for the general concept of a SIMD operation. E.g. "SIMD register" rather than "vector register".