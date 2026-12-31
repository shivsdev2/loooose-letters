# Tests

Basic unit tests using CTest, no external test library.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

test_utils, test_editor, test_physics, test_file_io and test_shell_terminal cover the main modules.
