#!/usr/bin/env python3
"""Turn a trained network into the file recognition/InkReader.cpp reads.

Purpose: the ink reader's network is trained in PyTorch (bidirectional LSTM
layers, a linear layer to the letters and a blank); this writes its numbers
so that the C++ needs no PyTorch.

Inputs: a model folder: model.pt (the state dict: lstm.*, out.*) and
alphabet.json (a list of characters).
Output: the file, big-endian on every host:
    'NINK', version 1, letters, hidden, layers, inputs       (6 longs)
    the letters, a byte each (ASCII)
    32-bit floats: for each layer, for each direction (forwards, backwards):
        the inputs' weights, a column (4 x hidden) for each input;
        the hidden state's, a column for each; the 4 x hidden biases
        (the gates in PyTorch's order: input, forget, cell, output)
    then the linear layer's weights, a column (letters + 1) for each of
    2 x hidden, and its biases; the blank is first
A trained network carries the terms of what it was trained on, and is not
in the repository.

Invocation (PyTorch and NumPy needed):
    python3 tools/recognition/inkreader_model.py <model folder> -o ink-model.bin
"""
import argparse, json, struct
from pathlib import Path

import numpy as np
import torch


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('folder')
    ap.add_argument('-o', '--output', required=True)
    a = ap.parse_args()
    letters = json.load(open(Path(a.folder) / 'alphabet.json'))
    net = {k: v.numpy() for k, v in torch.load(Path(a.folder) / 'model.pt', map_location='cpu', weights_only=True).items()}
    layers = sum(1 for k in net if k.startswith('lstm.weight_ih_l') and not k.endswith('_reverse'))
    hidden, inputs = net['lstm.weight_hh_l0'].shape[1], net['lstm.weight_ih_l0'].shape[1]
    out = struct.pack('>4s5L', b'NINK', 1, len(letters), hidden, layers, inputs) + ''.join(letters).encode('ascii')
    assert len(out) == 24 + len(letters)
    floats = lambda x: np.asarray(x, dtype='>f4').tobytes()
    for layer in range(layers):
        for way in ('', '_reverse'):
            name = '_l%d%s' % (layer, way)
            out += floats(net['lstm.weight_ih' + name].T) + floats(net['lstm.weight_hh' + name].T)
            out += floats(net['lstm.bias_ih' + name] + net['lstm.bias_hh' + name])
    out += floats(net['out.weight'].T) + floats(net['out.bias'])
    Path(a.output).write_bytes(out)
    print('%d letters, %d layers of %d, %d bytes' % (len(letters), layers, hidden, len(out)))


if __name__ == '__main__':
    main()
