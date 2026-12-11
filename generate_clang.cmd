mkdir build_clang
cd ./build_clang
cmake -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -G "Visual Studio 17 2022" -T ClangCL -DOpenGL_GL_PREFERENCE=GLVND ../
cd ..