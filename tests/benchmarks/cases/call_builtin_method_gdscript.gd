extends Node

# GDScript reference for the call_builtin_method case, so the two can be compared on the same build and machine.
# The orchestration For Loop includes its last index, hence 200001.
var v := Vector2(3, 4)
var sink: float

func run() -> void:
	for i in range(0, 200001):
		sink = v.length()
