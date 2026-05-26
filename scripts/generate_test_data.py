#!/usr/bin/env python3

import struct
import numpy as np
import os

def create_sample_vtk(filename, nx=20, ny=20, nz=20):
    os.makedirs(os.path.dirname(filename) if os.path.dirname(filename) else '.', exist_ok=True)
    
    x = np.linspace(-10, 10, nx)
    y = np.linspace(-10, 10, ny)
    z = np.linspace(-10, 10, nz)
    
    points = []
    for k in range(nz):
        for j in range(ny):
            for i in range(nx):
                points.append((x[i], y[j], z[k]))
    
    pressure = []
    velocity = []
    for (px, py, pz) in points:
        r = np.sqrt(px**2 + py**2 + pz**2)
        p = 100000 * np.exp(-r**2 / 50) + 101325
        pressure.append(p)
        vx = -py * np.exp(-r**2 / 100)
        vy = px * np.exp(-r**2 / 100)
        vz = 0
        velocity.append((vx, vy, vz))
    
    with open(filename, 'wb') as f:
        f.write(b'# vtk DataFile Version 3.0\n')
        f.write(b'Sample VTK file for testing\n')
        f.write(f'BINARY\n'.encode())
        f.write(f'DATASET STRUCTURED_POINTS\n'.encode())
        f.write(f'DIMENSIONS {nx} {ny} {nz}\n'.encode())
        f.write(f'ORIGIN {x[0]} {y[0]} {z[0]}\n'.encode())
        f.write(f'SPACING {x[1]-x[0]} {y[1]-y[0]} {z[1]-z[0]}\n'.encode())
        
        n_points = nx * ny * nz
        f.write(f'POINT_DATA {n_points}\n'.encode())
        
        f.write(f'SCALARS Pressure float 1\n'.encode())
        f.write(b'LOOKUP_TABLE default\n')
        f.write(struct.pack('>' + 'f' * len(pressure), *pressure))
        f.write(b'\n')
        
        f.write(f'VECTORS Velocity float\n'.encode())
        vel_flat = [v for vec in velocity for v in vec]
        f.write(struct.pack('>' + 'f' * len(vel_flat), *vel_flat))
        f.write(b'\n')
    
    print(f'Created {filename} with {n_points} points')
    print(f'  Pressure range: {min(pressure):.2f} - {max(pressure):.2f} Pa')
    return filename

def create_unstructured_vtk(filename, n_points=1000):
    os.makedirs(os.path.dirname(filename) if os.path.dirname(filename) else '.', exist_ok=True)
    
    np.random.seed(42)
    points = np.random.randn(n_points, 3) * 10
    
    pressure = 101325 + 1000 * np.exp(-np.sum(points**2, axis=1) / 50)
    
    with open(filename, 'wb') as f:
        f.write(b'# vtk DataFile Version 3.0\n')
        f.write(b'Unstructured grid sample\n')
        f.write(f'BINARY\n'.encode())
        f.write(f'DATASET UNSTRUCTURED_GRID\n'.encode())
        
        f.write(f'POINTS {n_points} float\n'.encode())
        points_flat = points.flatten()
        f.write(struct.pack('>' + 'f' * len(points_flat), *points_flat))
        f.write(b'\n')
        
        f.write(f'POINT_DATA {n_points}\n'.encode())
        f.write(f'SCALARS Pressure float 1\n'.encode())
        f.write(b'LOOKUP_TABLE default\n')
        f.write(struct.pack('>' + 'f' * len(pressure), *pressure))
        f.write(b'\n')
    
    print(f'Created {filename} with {n_points} points')
    return filename

if __name__ == '__main__':
    import sys
    data_dir = './data'
    os.makedirs(data_dir, exist_ok=True)
    
    print('Generating sample VTK files for testing...')
    create_sample_vtk(f'{data_dir}/sample_structured.vtk', nx=30, ny=30, nz=30)
    create_unstructured_vtk(f'{data_dir}/sample_unstructured.vtk', n_points=5000)
    
    print('\nDone! You can now use these files to test the VTK Post-Processor.')
    print('\nExample API calls:')
    print('  # Load dataset')
    print('  curl -X POST http://localhost:8080/api/datasets \\')
    print('    -H "Content-Type: application/json" \\')
    print('    -d \'{"name": "test", "path": "./data/sample_structured.vtk"}\'')
    print('')
    print('  # Query point')
    print('  curl -X POST http://localhost:8080/api/query/point \\')
    print('    -H "Content-Type: application/json" \\')
    print('    -d \'{"dataset": "test", "x": 0, "y": 0, "z": 0}\'')
