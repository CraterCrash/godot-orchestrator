extends Node

# GDScript reference for the fibonacci case, so the two can be compared on the same build and machine.
var sink: Variant

func run() -> void:
	sink = fib(25)

func fib(n: int) -> int:
	if n < 2:
		return n
	return fib(n - 1) + fib(n - 2)
