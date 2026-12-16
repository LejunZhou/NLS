# Notice: origin of the code

This repository combines code written for the NLS project with code
from LKH-AMZ. This file says which part is which.

## Code from LKH-AMZ

LKH-AMZ is a version of the Lin-Kernighan-Helsgaun solver that Keld
Helsgaun wrote for the 2021 Amazon Last Mile Routing Research Challenge
(repository `heldstephan/jpt-amz` on GitHub, directory `LKH-AMZ`). It is
distributed under the MIT license, copyright (c) 2021 Keld Helsgaun.
The license text is in [LICENSE-LKH-AMZ.txt](LICENSE-LKH-AMZ.txt) and
applies to the following parts of this repository.

**`solver/src/base`** holds 47 files.

- 31 are LKH-AMZ files without changes other than white space:
  `Activate.c`, `AddCandidate.c`, `AddTourCandidates.c`, `Ascent.c`,
  `C.c`, `Connect.c`, `FixedCandidates.c`, `GenerateCandidates.c`,
  `Heap.c`, `Heap.h`, `IsCandidate.c`, `IsPossibleCandidate.c`,
  `KSwapKick.c`, `LKH.c`, `MergeTourWithBestTour.c`, `MergeWithTour.c`,
  `Minimum1TreeCost.c`, `MinimumSpanningTree.c`, `NormalizeNodeList.c`,
  `PrepareKicking.c`, `PrintParameters.c`, `ReadLine.c`,
  `RecordBestTour.c`, `RecordBetterTour.c`, `RemoveFirstActive.c`,
  `Statistics.c`, `StatusReport.c`, `SymmetrizeCandidateSet.c`,
  `eprintf.c`, `fscanint.c`, `printff.c`.
- 11 are LKH-AMZ files that this project changed: `Between.c`,
  `CandidateReport.c`, `Distance.c`, `Forbidden.c`, `GetTime.c`,
  `Hashing.c`, `Hashing.h`, `LKHmain.c`, `Random.c`, `Segment.h`,
  `WriteTour.c`.
- 1 is adapted from an LKH-AMZ file: `MergeWithBestTourIPT.c`, from
  `MergeWithTour.c` (the same transcription loop, for directed tours).
- 4 were written for this project: `FastRead.c`, `FastRead.h`,
  `ReadHeatmap.c`, `ReadHeatmap.h`.

**`solver/src/atsp` and `solver/src/constrained`**, the two search
cores, are derived works. Each file that has the name of an LKH-AMZ
file started from that file and keeps parts of it:
`AdjustCandidateSet.c`, `AllocateStructures.c`, `ChooseInitialTour.c`,
`CreateCandidateSet.c`, `FindTour.c`, `Improvement.c`, `LinKernighan.c`,
`LKH.h`, `Penalty.c`, `ReadParameters.c`, `ReadProblem.c`,
`RestoreTour.c`, `StoreTour.c`. How much remains differs from file to
file: the readers and the trial loop are close to LKH-AMZ, the descent
and the penalty functions were rewritten for directed tours. The other
four files of each core were written for this project:
`BuildInCandidates.c`, `GenerateHeatmapCandidates.c`, `Moves.c` and
`Reconnect.c`; the last two take the place of `SpecialMove.c` and
`Flip.c` of LKH-AMZ.

The tour files that the solver writes carry the line
`Found by LKH-AMZ [Keld Helsgaun]`, which the output code of LKH-AMZ
prints.

## Ideas from LKH-3

The search re-implements, for directed tours, ideas of LKH-3 by Keld
Helsgaun: the trial loop with a restart built around the best tour, the
Lin-Kernighan descent that chains sequential 5-exchanges, the
non-sequential moves, the merging of tours by partial transcription,
and the penalty functions and the acceptance rule for constrained
problems. The comments in the sources name the LKH-3 function that a
function corresponds to. This repository contains no code of LKH-3: the
functions were written anew for a tour representation in which no
segment is ever reversed.

References:

- K. Helsgaun, "An effective implementation of the Lin-Kernighan
  traveling salesman heuristic", European Journal of Operational
  Research 126 (2000), 106-130.
- K. Helsgaun, "An extension of the Lin-Kernighan-Helsgaun TSP solver
  for constrained traveling salesman and vehicle routing problems",
  technical report, Roskilde University, 2017.

## Code of this project

Everything else was written for this project: `solver/src/nls.c`,
`solver/src/dispatch.h`, `solver/Makefile`, the files named above as
written for this project, the changes to the LKH-AMZ files, the
guidance package and its pretrained models (`guidance/`), the examples
(`examples/`), the tests (`tests/`) and the README.

The network of the guidance package is the residual gated graph
convolutional network that Joshi, Laurent and Bresson (2019) applied to
the traveling salesman problem, an architecture introduced by Bresson
and Laurent (2017). The layer classes in
`guidance/nls_guidance/model.py` keep the structure and the parameter
names of the public implementation of that network (repository
`chaitjo/graph-convnet-tsp` on GitHub, MIT license, copyright (c) 2019
Chaitanya Joshi, Thomas Laurent, Xavier Bresson).

This project's own code is distributed under the MIT license; the text
is in the file `LICENSE` at the top of the repository.
