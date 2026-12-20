extends Node

# GDScript reference for the iterate_array case, so the two can be compared on the same build and machine.
# The orchestration For Loop includes its last index, hence 2000.
var arr: Array = range(100)
var sink

func run() -> void:
	for i in range(0, 2000):
		for e in arr:
			sink = e
