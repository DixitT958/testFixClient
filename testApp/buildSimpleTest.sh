#!/bin/bash



mkdir -p build_simple_test
cd build_simple_test
cmake -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH="/usr/local" ..
make -j$(nproc)

