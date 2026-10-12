import os
import sys

# Make tools/*.py importable as top-level modules in the tests.
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
