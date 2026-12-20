extends Node

# GDScript reference for the call_native_typed case, so the two can be compared on the same build and machine.
# The orchestration For Loop includes its last index, hence 200001.
var node: Node
var sink: int

func run() -> void:
	node = self
	for i in range(0, 200001):
		sink = node.get_child_count(false)
