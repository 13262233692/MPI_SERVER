#!/usr/bin/env python3

import requests
import json
import time
import sys

BASE_URL = "http://localhost:8080"

def test_health():
    print("\n=== Testing Health Check ===")
    try:
        r = requests.get(f"{BASE_URL}/health")
        print(f"Status: {r.status_code}")
        print(f"Response: {r.json()}")
        return r.status_code == 200
    except Exception as e:
        print(f"Error: {e}")
        return False

def test_load_dataset(name, path):
    print(f"\n=== Loading Dataset: {name} ===")
    try:
        payload = {"name": name, "path": path}
        r = requests.post(f"{BASE_URL}/api/datasets", json=payload)
        print(f"Status: {r.status_code}")
        print(f"Response: {r.json()}")
        return r.status_code == 200
    except Exception as e:
        print(f"Error: {e}")
        return False

def test_list_datasets():
    print("\n=== Listing Datasets ===")
    try:
        r = requests.get(f"{BASE_URL}/api/datasets")
        print(f"Status: {r.status_code}")
        print(f"Response: {json.dumps(r.json(), indent=2)}")
        return r.status_code == 200
    except Exception as e:
        print(f"Error: {e}")
        return False

def test_query_point(dataset, x, y, z, field="Pressure"):
    print(f"\n=== Querying Point ({x}, {y}, {z}) ===")
    try:
        payload = {
            "dataset": dataset,
            "x": x,
            "y": y,
            "z": z,
            "field": field
        }
        r = requests.post(f"{BASE_URL}/api/query/point", json=payload)
        print(f"Status: {r.status_code}")
        print(f"Response: {json.dumps(r.json(), indent=2)}")
        return r.status_code == 200
    except Exception as e:
        print(f"Error: {e}")
        return False

def test_batch_query(dataset, points):
    print(f"\n=== Batch Querying {len(points)} Points ===")
    try:
        payload = {
            "dataset": dataset,
            "points": [{"x": p[0], "y": p[1], "z": p[2]} for p in points]
        }
        start = time.time()
        r = requests.post(f"{BASE_URL}/api/query/batch", json=payload)
        elapsed = time.time() - start
        print(f"Status: {r.status_code}")
        print(f"Time: {elapsed*1000:.2f} ms")
        if r.status_code == 200:
            data = r.json()
            print(f"Results count: {len(data.get('results', []))}")
        return r.status_code == 200
    except Exception as e:
        print(f"Error: {e}")
        return False

def test_dataset_info(name):
    print(f"\n=== Dataset Info: {name} ===")
    try:
        r = requests.get(f"{BASE_URL}/api/datasets/{name}")
        print(f"Status: {r.status_code}")
        print(f"Response: {json.dumps(r.json(), indent=2)}")
        return r.status_code == 200
    except Exception as e:
        print(f"Error: {e}")
        return False

def main():
    print("VTK Post-Processor API Test Client")
    print("=" * 50)
    
    if len(sys.argv) > 1:
        global BASE_URL
        BASE_URL = sys.argv[1]
    
    print(f"Server: {BASE_URL}")
    
    tests_passed = 0
    tests_total = 0
    
    tests_total += 1
    if test_health():
        tests_passed += 1
    
    tests_total += 1
    if test_load_dataset("sample", "./data/sample_structured.vtk"):
        tests_passed += 1
    
    tests_total += 1
    if test_list_datasets():
        tests_passed += 1
    
    tests_total += 1
    if test_dataset_info("sample"):
        tests_passed += 1
    
    tests_total += 1
    if test_query_point("sample", 0, 0, 0):
        tests_passed += 1
    
    tests_total += 1
    if test_query_point("sample", 5, 3, -2):
        tests_passed += 1
    
    import numpy as np
    np.random.seed(42)
    points = [(np.random.uniform(-8, 8), 
               np.random.uniform(-8, 8), 
               np.random.uniform(-8, 8)) for _ in range(100)]
    tests_total += 1
    if test_batch_query("sample", points):
        tests_passed += 1
    
    print("\n" + "=" * 50)
    print(f"Tests passed: {tests_passed}/{tests_total}")
    print(f"Success rate: {tests_passed/tests_total*100:.1f}%")
    print("=" * 50)

if __name__ == "__main__":
    main()
