extends Node

# GDScript reference for the construct_builtin case, so the two can be compared on the same build and machine.
# The orchestration For Loop includes its last index, hence 200001.
var f := 1.5
var sink_v: Vector2

func run() -> void:
	for i in range(0, 200001):
		sink_v = Vector2(f, 2.0)
