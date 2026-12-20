extends Node

# GDScript reference for the get_indexed case, so the two can be compared on the same build and machine.
# The orchestration For Loop includes its last index, hence 200001.
var arr: Array = [1, 2, 3]
var sink

func run() -> void:
	for i in range(0, 200001):
		sink = arr[0]
