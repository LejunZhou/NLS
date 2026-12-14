"""Learned guidance for the NLS solver.

A graph network predicts, for every arc of a routing problem, how likely the
arc is to belong to a good tour. The scores are written to a heatmap file,
from which the solver builds its candidate lists.

Modules:

    problem   reader for the problem files of the solver
    features  problem -> input of the network, per problem class
    model     the network and its checkpoint files
    heatmap   logits -> scores -> heatmap file
    export    command line: problem files -> heatmap files
    dataset   training data: format, and a builder from problems and tours
    train     command line: dataset -> checkpoint
"""

from .features import ModelInputs, build_inputs
from .heatmap import read_heatmap, scores_from_logits, write_heatmap
from .model import GuidanceModel, ModelConfig, load_checkpoint, save_checkpoint
from .problem import PROBLEM_CLASSES, Problem, read_problem, read_tour

__version__ = "1.0.0"

__all__ = [
    "PROBLEM_CLASSES", "Problem", "read_problem", "read_tour",
    "ModelInputs", "build_inputs",
    "GuidanceModel", "ModelConfig", "load_checkpoint", "save_checkpoint",
    "scores_from_logits", "write_heatmap", "read_heatmap",
]
