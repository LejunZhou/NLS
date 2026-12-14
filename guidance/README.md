# Guidance models

This folder holds the learned part of NLS: a graph network that reads a
routing problem and gives every arc a score, the higher the more likely
the arc belongs to a good tour. The scores are written to a heatmap
file, from which the solver builds its candidate lists.

The package `nls_guidance` does three things:

1. `python -m nls_guidance.export` writes the heatmap file of a problem
   file with one of the five pretrained models (or with a model of your
   own);
2. `python -m nls_guidance.dataset` builds a training dataset from
   problem files and tours;
3. `python -m nls_guidance.train` trains a model on such a dataset.

```
guidance/
  README.md
  requirements.txt
  checkpoints/          the pretrained models: atsp.pt, acvrp.pt, atsptw.pt,
                        acvrptw.pt, pdtsp.pt, and their MD5SUMS
  nls_guidance/
    problem.py          reader for the problem files of the solver
    features.py         problem -> input of the network, per problem class
    model.py            the network and its checkpoint files
    heatmap.py          logits -> scores -> heatmap file
    export.py           command line: problem files -> heatmap files
    dataset.py          dataset format, builder from problem files and tours
    train.py            command line: dataset -> checkpoint
```

## Requirements

Python 3.8 or later with PyTorch (2.0 or later) and NumPy:

```
pip install -r requirements.txt
```

A GPU is optional for export and strongly recommended for training.
There is no installation step for the package itself: run the commands
below from this folder, or add this folder to `PYTHONPATH`. Where
Python 3 is installed under the name `python3`, type `python3` in the
commands.

The package was tested with Python 3.12 and PyTorch 2.7 (CUDA 11.8) /
NumPy 1.26, and with PyTorch 2.11 (CPU) / NumPy 2.2.

## The pretrained models

One model per problem class. The class of a problem is inferred from
the sections of its problem file (see
[docs/file-formats.md](../docs/file-formats.md)):

| Class | Problem file has | Checkpoint |
|---|---|---|
| `atsp` | the cost matrix only | `checkpoints/atsp.pt` |
| `acvrp` | `CAPACITY`, `DEMAND_SECTION` (one or more vehicles) | `checkpoints/acvrp.pt` |
| `atsptw` | `TIME_WINDOW_SECTION` | `checkpoints/atsptw.pt` |
| `acvrptw` | `CAPACITY`, `DEMAND_SECTION`, `TIME_WINDOW_SECTION` | `checkpoints/acvrptw.pt` |
| `pdtsp` | `PICKUP_AND_DELIVERY_SECTION` (one vehicle) | `checkpoints/pdtsp.pt` |

Other combinations (pickup and delivery with a capacity, with time
windows or with several vehicles) have no model; the export command
says so and stops. Service times are read but are not an input of any
model.

All five models have the same architecture: a residual gated graph
convolution on the complete directed graph, 10 layers of width 128, one
output per arc, about 720,000 parameters. They differ in their inputs
(next section) and in their training data:

| Class | Training instances | Nodes N | Tours per instance | Epochs |
|---|---|---|---|---|
| `atsp` | 50,000 generated, 5,984 from real delivery routes | 100; 33 to 238 | 1 | 100 |
| `acvrp` | 10,000 generated | 44 to 114 | 5 | 200 |
| `atsptw` | 9,992 generated | 100 | 1 | 200 |
| `acvrptw` | 10,000 generated | 44 to 114 | 1 | 200 |
| `pdtsp` | 10,000 generated | 100 | 1 | 200 |

N counts the nodes of the search: the nodes of the problem file plus
one depot copy for every vehicle after the first. A model reflects the
instances it was trained on. A problem of a very different size or cost
structure still gets a valid heatmap, but nothing is known about its
quality; for such problems train a model on your own instances
(sections 2 and 3).

## Input features

The network sees a problem as a complete directed graph on N nodes with
a feature vector per arc and a feature vector per node.

| Class | Edge features | Node features |
|---|---|---|
| `atsp` | cost | none |
| `acvrp` | cost | is_depot, demand / capacity |
| `atsptw` | cost | is_depot, earliest / horizon, latest / horizon |
| `acvrptw` | cost | is_depot, demand / capacity, earliest / horizon, latest / horizon |
| `pdtsp` | cost, partner flag | is_depot, is_pickup, is_delivery |

- **cost**: the arc cost divided by the largest arc cost of the
  instance. The diagonal is 0.
- **partner flag**: +1 on the arc from a pickup node to its delivery
  node, -1 on the reverse arc, 0 elsewhere.
- **is_depot**: 1 for the depot and its copies.
- **demand / capacity**: 0 for the depot and its copies.
- **horizon**: the latest time of the depot. Depot copies get the
  window (0, 1).
- **Depot copies**: a problem with m vehicles has m - 1 copies of the
  depot, appended after the n nodes of the file. A copy has the costs
  of the depot, and an arc between two depot nodes costs 0. This is the
  node layout of the solver, so the heatmap has N = n + m - 1 rows and
  columns in the order the solver expects.
- **Noise**: the input vector of a node has 32 entries. The node
  features fill the last ones; the others are standard normal noise,
  drawn anew in every forward pass, in training and in inference. The
  noise gives every node an identity.

`nls_guidance/features.py` is the single place where these features are
computed, for export and for training data alike.

## 1. Export a heatmap

```
python -m nls_guidance.export ../examples/acvrp/acvrp.vrp --out heatmaps
```

```
../examples/acvrp/acvrp.vrp -> heatmaps/acvrp.heat  (acvrp, 15 nodes)
```

(On Windows the paths are printed with backslashes.) The file
`heatmaps/acvrp.heat` has 15 rows of 15 scores (13 nodes and two depot
copies). Name it as `HEATMAP_FILE` in the parameter file of
the solver, for example in `examples/acvrp`:

```
PROBLEM_FILE = acvrp.vrp
HEATMAP_FILE = ../../guidance/heatmaps/acvrp.heat
MAX_TRIALS = 100
SEED = 1
TOUR_FILE = acvrp.tour
```

Several files and folders can be given at once. A folder stands for all
files in it that end in `.atsp`, `.vrp` or `.tsp`, in natural order of
their names (`2.atsp` before `10.atsp`). Each problem is served by the
model of its class:

```
python -m nls_guidance.export ../examples/atsp ../examples/atsptw --out heatmaps
```

```
../examples/atsp/atsp.atsp -> heatmaps/atsp.heat  (atsp, 15 nodes)
../examples/atsptw/atsptw.atsp -> heatmaps/atsptw.heat  (atsptw, 12 nodes)
```

Options (`python -m nls_guidance.export --help`):

| Option | Meaning |
|---|---|
| `--out DIR` | folder for the heatmap files; `NAME.EXT` gives `DIR/NAME.heat` |
| `--checkpoint FILE` | use this checkpoint for every problem instead of the pretrained one of its class |
| `--device cpu\|cuda` | default: `cuda` if a GPU is available, else `cpu` |
| `--batch-size B` | instances per forward pass (default 1) |
| `--seed S` | seed of the noise (default 0) |
| `--reseed` | seed before every forward pass, with S + k for pass k |
| `--quiet` | do not print a line per file |

A 100-node instance takes about 0.03 s on a GPU. Memory grows with the
square of the number of nodes: a 1000-node instance needs about 2.4 GB
of GPU memory and 2 s.

The scores in the file are the outputs of the network (logits), shifted
by one constant per instance so that the smallest score off the
diagonal is 0.001; the diagonal is 0. The solver only compares scores,
within a row and, for problems without constraints, within a column. A
shift keeps both orders.

The same steps from Python:

```python
from nls_guidance import read_problem, write_heatmap
from nls_guidance.export import HeatmapExporter

exporter = HeatmapExporter(device="cpu", seed=0)
problem = read_problem("../examples/pdtsp/pdtsp.atsp")
scores = exporter([problem])[0]        # (N, N) float64 array
write_heatmap("pdtsp.heat", scores)
```

## 2. Build a dataset

A model is trained to imitate good tours. The training data are
problems with one or more tours each, for example the tour files the
solver writes in long runs.

```
python -m nls_guidance.dataset instances/ --tours tours/ --out dataset/
```

```
dataset/data_n52.npz: 1 instances, edge (52, 52, 1), node (52, 4), tours (52,)
dataset/data_n57.npz: 1 instances, edge (57, 57, 1), node (57, 4), tours (57,)
...
```

(The lines are from twelve instances with capacity and time windows;
one file is written per size N.)

- `instances/` holds problem files of one class.
- `tours/` holds the tours. The tours of `NAME.EXT` are `NAME.tour` and
  `NAME.*.tour` (for example `NAME.1.tour`, `NAME.2.tour`). Every
  problem needs the same number of tours. A tour file is a file as the
  solver writes it (`TOUR_FILE`): a `TOUR_SECTION` that lists the N
  nodes of the search, depot copies included, closed by `-1`.
- Tours are not checked for feasibility or quality. The model learns to
  imitate what it is given.

### Dataset format

A dataset is a folder of `.npz` files (NumPy archives). Each file holds
instances of one problem class and one size N, exactly as the network
sees them:

| Array | Type and shape | Content |
|---|---|---|
| `problem_class` | string | `atsp`, `acvrp`, `atsptw`, `acvrptw` or `pdtsp` |
| `edge` | float32 (B, N, N, C) | edge features, C = 1 (2 for `pdtsp`) |
| `node` | float32 (B, N, A) | node features, A = 0, 2, 3, 4, 3 for the five classes |
| `tours` | int32 (B, N) or (B, S, N) | S tours per instance: the nodes 0 to N - 1 in tour order |

`edge[b, i, j]` describes the arc from node i to node j. A tour is a
directed cycle: the last node is followed by the first. Nodes are
numbered from 0 (node k of the problem file is index k - 1; depot
copies are n to N - 1).

With several tours per instance the training target of an arc is the
share of the tours that contain it. For a problem with several vehicles
the depot copies are interchangeable, so the builder puts the routes of
every tour in a fixed order (by their smallest customer, unused
vehicles last). Two tours with the same routes then give the same
target.

You can also write these files yourself (`numpy.savez`), or call
`nls_guidance.dataset.save_dataset_file`, which checks the shapes.

## 3. Train a model

```
python -m nls_guidance.train dataset/ --out model/
```

```
size 100: 720 training, 80 validation instances, batch 8
class atsptw, 719617 parameters, device cuda
epoch 1/8: train loss 3.659997, validation loss 3.106628, recall@8 0.6792, recall@2 0.2814, lr 0.0003
epoch 2/8: train loss 2.891099, validation loss 2.678198, recall@8 0.7795, recall@2 0.4026, lr 0.000289
...
epoch 8/8: train loss 2.165724, validation loss 2.160524, recall@8 0.8917, recall@2 0.5294, lr 2.58e-05
done: model/best.pt (validation loss 2.160524)
```

(The lines above are from a run on 800 time-window instances with
`--epochs 8 --batch-ref 8`.) The run writes

| File | Content |
|---|---|
| `model/best.pt` | the checkpoint of the epoch with the lowest validation loss; pass it to the export command with `--checkpoint` |
| `model/last.pt` | the full state after the last finished epoch, for `--resume` |
| `model/log.csv` | one line per epoch |

`recall@8` is the share of nodes whose successor in the tour is among
the 8 highest scores of their row, that is, the share of tour arcs that
candidate lists of length 8 would contain.

**Loss.** For an instance with tour matrix T (T[i, j] = 1 if the tour
goes from i to j) and logits Z, the loss is the mean of two
cross-entropies: a softmax over every row of Z against the row of T
(which node follows i), and a softmax over every column of Z against
the column of T (which node precedes j). Self-loops are excluded.

**Defaults** are the recipe of the pretrained models:

| Option | Default | Meaning |
|---|---|---|
| `--epochs` | 200 | passes over the training data; also the length of the learning-rate schedule (the `atsp` model: 100) |
| `--lr` | 3e-4 | AdamW; cosine schedule from this value down to 1/20 of it |
| `--weight-decay` | 1e-4 | on weight matrices only |
| `--batch-ref` | 64 | batch size at N = 100; size N gets `batch-ref * (100 / N)^2`. Choose it by the memory of the GPU (see below) |
| `--batch-min` | 4 | smallest batch size, for large N |
| `--val-fraction` | 0.1 | share of the instances of each size held out for validation |
| `--hidden-dim`, `--num-layers`, `--node-dim` | 128, 10, 32 | size of the network |
| `--seed` | 0 | initial weights, batch order, noise |
| `--device` | `cuda` if available | |
| `--resume` | | continue from `model/last.pt` |

There is no early stopping; the run always uses all epochs and keeps
the best one.

**Batches.** Instances are grouped by size N, and a batch holds
instances of one size. The validation instances of a size are chosen by
a permutation with a fixed seed, independent of `--seed`. A size with
fewer than 10 instances is used for training only.

**Memory and time.** A training step on B instances of N nodes needs
about `19 * B * N^2 * hidden-dim * num-layers` bytes on the device:
0.23 GB per instance of 100 nodes at the default size, so about 15 GB
for `--batch-ref 64` and 2 GB for `--batch-ref 8`. On a GeForce RTX
4060 (8 GB, `--batch-ref 8`) training runs at roughly 60 instances of
100 nodes per second; 10,000 instances and 200 epochs take on the order
of nine hours there.

**Resuming.** `last.pt` stores the weights, the optimizer, the schedule
and the states of the random generators. A run that is stopped and
continued with `--resume` and the same options gives the same result as
an uninterrupted run.

## Reproducibility

Besides the problem and the checkpoint, three things shape the numbers
in a heatmap:

- **The batch.** The normalization layers of the network use the
  statistics of the batch at hand, in training and in inference (they
  keep no running averages). An instance therefore gets different
  scores when it is processed alone and when it shares a forward pass
  with other instances. The default is one instance per pass.
- **The noise.** It is drawn from the global random generator of
  PyTorch on the device of the model. `--seed S` seeds that generator
  once at the start of a run; the passes then draw from one stream, so
  the heatmap of a file depends on the files processed before it. With
  `--reseed`, pass k (k = 0, 1, ...) is seeded with S + k instead. The
  generators of CPU and GPU give different numbers for the same seed.
  On the CPU the network is built after seeding and its discarded
  initial weights come from the same generator, which is part of what
  "seed S" means there.
- **The arithmetic.** The result of float32 arithmetic depends on the
  device, the GPU model and library versions, and on the CPU on the
  number of threads. Such differences are below 1e-4 in the scores and
  rarely change a candidate list.

Any batch size, seed and device give a valid heatmap: the models were
trained with fresh noise in every step, and no seed is special. To get
the same file again, repeat the same command on the same files in the
same environment.

### How the heatmaps of the paper's experiments were made

All of them with the pretrained checkpoints of this folder, instances
in the order of their numbers (0, 1, 2, ...), on a GeForce RTX 4060
with PyTorch 2.7.0 (CUDA 11.8) and NumPy 1.26.4.

| Benchmark set | Class | Device | Batch | Seed | Options |
|---|---|---|---|---|---|
| ATSP, 100 nodes (128 instances) | `atsp` | GPU | all 128 in one pass | 0, once | `--device cuda --batch-size 128` |
| ATSP, 1000 nodes (100 instances) | `atsp` | GPU | 1 | 0, once | `--device cuda` |
| Amazon ATSP (128 instances) | `atsp` | CPU, 14 threads | 1 | 0, once | `--device cpu` |
| ACVRP, Amazon ACVRP | `acvrp` | GPU | 1 | k for instance k | `--device cuda --reseed` |
| ATSPTW, Amazon ATSPTW | `atsptw` | GPU | 1 | k for instance k | `--device cuda --reseed` |
| ACVRPTW, Amazon ACVRPTW | `acvrptw` | GPU | 1 | k for instance k | `--device cuda --reseed` |
| PDTSP | `pdtsp` | GPU | 1 | k for instance k | `--device cuda --reseed` |

What this package reproduces:

- **The seven sets with constraints.** Exporting the folder of problem
  files with the options of the table gives the published heatmap files
  character for character (checked on all 896 files, in the environment
  named above). A single instance k can be reproduced alone with
  `--seed k`.
- **The three ATSP sets.** Their heatmaps were computed from the cost
  matrices in floating point, as the instance generators produced them.
  The problem files hold the same costs as integers (multiplied by 10^6
  and truncated; for the Amazon set, travel times multiplied by 100),
  and their diagonal carries no information, whereas a few of the
  original matrices have non-zero diagonal entries. An export from the
  problem files therefore starts from inputs that differ in the seventh
  digit, and its scores differ from the published ones in the fourth
  decimal (largest difference 3e-4 for 100 nodes, 8e-4 for 1000 nodes,
  1e-2 for the Amazon set). The ordered top-8 lists of the rows are the
  same on 12,799 of 12,800 rows (100 nodes), 7,993 of 8,000 rows (eight
  instances of 1000 nodes) and 1,115 of 1,117 rows (nine Amazon
  instances). Given the original matrices through the Python interface
  (`features.normalize_costs`, `HeatmapExporter.scores`), the package
  reproduces the published files character for character (checked on
  all 128, on 8 and on 9 instances of the three sets).

In another environment (another GPU, another PyTorch build, another
number of CPU threads) expect differences in the last digits of the
scores.

## Checkpoint files

A checkpoint is a dictionary saved with `torch.save` and read with
`torch.load(..., weights_only=True)`:

| Entry | Content |
|---|---|
| `state_dict` | the parameters of the network |
| `config` | its size: `node_feature_dim`, `hidden_dim`, `num_layers`, `mlp_layers`, `edge_feature_dim` |
| `problem_class` | the class the model was trained for |
| `node_features` | the number of node features it was trained with |
| `epoch`, `val_loss` | files written by `nls_guidance.train` only: the epoch of the checkpoint and its validation loss |

The five pretrained files have this format. The export command refuses
a checkpoint that does not fit the class of a problem: the number of
edge features is always compared, the class and the number of node
features when the file records them. `checkpoints/MD5SUMS` lists the
checksums of the pretrained files.
