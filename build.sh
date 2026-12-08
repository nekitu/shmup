#!/bin/bash

cd build
make -j"$(nproc)" config=Release
cd ..
