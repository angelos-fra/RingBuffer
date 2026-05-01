#!/usr/bin/env bash

rm -rf bld
cmake -S . -B bld
cmake --build bld

./bld/tests
