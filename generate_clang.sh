#!/bin/bash

mkdir build_clang

cd ./build_clang
CC=clang CXX=clang++ cmake -G "Unix Makefiles" -DOpenGL_GL_PREFERENCE=GLVND ../
