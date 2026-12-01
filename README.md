Portable C++20 source that finds solutions to 4x4x4 cube puzzles like Tetris and Bedlam. Puzzles are specified by classes that provide piece descriptions and a few other supporting functions. The method is multi-thread exhaustive enumeration with search tree pruning based on 3D connectivity analysis that rejects impossible partial configurations.

Puzzle descriptors are provided for an 8-piece "Woodbox" puzzle I got at a craft show, the 12-piece Tetris cube, the 13-piece Bedlam cube, and Rick Eason's 8-piece L-Elements cube.

There are two versions of the code. In the inheritance version the puzzle solver is an abstract base class, with derived classes for specific puzzles that provide piece descriptions and supporting virtual functions. In the template version, the solver is a template class whose template parameter is a class with static members that provide the puzzle-specific information. It was expected that the template version would be faster, and indeed it is when both are compiled with the GNU G++ tool chain for an ARM/Linux target. The inheritance version is faster when both are compiled with the Visual Studio 2022 tool chain for an x64/Windows target, which suggests weakness in Microsoft's optimizer.

The code uses a simple commandline interface that allows the user the specify various operating parameters and which puzzles to solve. Run with no commandline arguments to see the list of options.

Originally written in 2009 for C++98 and a Windows-specific target, updated in 2026 for C++20 and portability.

Tested with the Visual Studio 2022 x64/Windows target tool chain, and the Windows cross-compiler aarch64-none-linux-gnu-g++ (Arm GNU Toolchain 14.2.Rel1).

Copyright (c) 2009, 2010, 2026 Bill Silver of Nobleboro, Maine. I grant you
a non-exclusive license to do as you please with the following source code
at your own risk, as long as you include this copyright notice in copies or
derived works made from porions or the entirety of the code.

