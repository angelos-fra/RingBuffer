A header-only, thread-safe Ring Buffer implementation in C++20, designed to support Multiple Producer Multiple Consumer (MPMC) scenarios.

The implementation provides configurable write policies and blocking/non-blocking read operations.

## Features
- Header-only implementation.
- Thread-safe operations.
- MPMC support.
- Blocking and non-blocking reads.
- Configurable write policies.
- C++20.

## Requirements
- CMake 3.16 or higher.
- A compiler with C++20 support.

## Tests
The project includes GoogleTest-based unit tests covering both single-threaded and multi-threaded scenarios.

Test prerequisites:
- GoogleTest

Configure:
> cd test
> cmake -S . -B bld

Compile:
> cmake --build bld

Run tests:
> ./bld/tests
