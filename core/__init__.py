"""Cross-service infrastructure shared by the Python services.

Dependency direction: ``core`` <- ``services`` <- ``backend``. Nothing in
``core`` may import from ``services`` or ``backend``.
"""
