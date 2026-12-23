# sh4cpp - the C++ front end

`sh4cc -P` runs the preprocessor, `sh4cpp` turns C++ into C, `sh4cc` compiles that. `cpp/sh4cxx` does
all three, and links. [doc/CPP.TXT](../doc/CPP.TXT) is the manual, [doc/ABI.TXT](../doc/ABI.TXT) describes
objects and names.

| file | |
|---|---|
| `sh4cpp.c` | start, options, `-init`; includes the rest |
| `src/base.c` | memory, text buffers, words of the input, types |
| `src/names.c` | scopes, lookup, layout of classes, decorated names |
| `src/ctext.c` | expressions as trees, and as C text |
| `src/convert.c` | conversions, choice of overloads, calls, temporaries |
| `src/expr.c` | parsing of expressions, new, delete, casts |
| `src/template.c` | arguments, deduction, instances, qualified names |
| `src/decl.c` | declarations, classes, templates |
| `src/stmt.c` | statements, initializers, destructors, functions |
| `src/output.c` | vtables, thunks, RTTI, file level, order of the output |

A function body is read twice: skipped when it is met, and compiled when the function is needed, with the
scope it was written in. That is how members may use what the class declares later, and it is the whole
of the template mechanism: an instance is the same words with other meanings for the parameters.

Trees are thrown away after each function. Types, names and text stay.

`make check` runs `test/cpp`: programs whose output must be g++'s, names and sizes that must be
Microsoft's (as clang makes them), and sh4cpp built by sh4cc.
