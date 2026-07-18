#!/bin/bash
cd "$(dirname "$0")"
glslc shader.vert -o vert.spv
glslc shader.frag -o frag.spv
glslc shader_compute.frag -o compute_frag.spv
glslc shader_compute.vert -o compute_vert.spv
glslc shader.comp -o compute.spv
