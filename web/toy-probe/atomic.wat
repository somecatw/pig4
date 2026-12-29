(module
  (import "env" "memory" (memory 1 32768 shared))
  (func (export "increment") (result i32)
    (i32.atomic.rmw.add (i32.const 0) (i32.const 1))))
