#include "test_macros.hpp"

// "Drop" is an ordinary trait whose "drop" takes "self" by move. It is called explicitly, or by the compiler wherever a
// value still owned ends its lifetime: at its scope's end, at an early exit, on an overwrite, and at the end of the
// statement of a temporary or a discarded value. There are no drop flags: a value held on only some of the paths that
// meet is dropped on each path still holding it, before they meet.

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstDestructors,
  test_valid_drop_called_explicitly, R"(
  cls Handle { !public fd: S32 }

  sup Handle ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Handle(fd) = self
    }
  }

  fun f() -> Void {
    let h = Handle(fd=1)
    drop(h)
  }
)");

// "drop" is found through a superimposition chain like any other method, so a type that inherits its destructor is
// destroyed by the one it inherits.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstDestructors,
  test_valid_drop_inherited_through_a_chain, R"(
  cls Base { !public fd: S32 }
  cls Derived { }

  sup Base ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Self(fd) = self
    }
  }

  sup Derived ext Base { }

  fun f() -> Void {
    let d = Derived(fd=1)
  }
)");

// A copyable type has no destructor (E131 if it tried), so it does not satisfy "Drop": a number is not one.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstDestructors,
  test_invalid_copyable_type_is_not_drop,
  SppFunctionCallNoValidSignaturesError, R"(
  fun discard[T: std::ops::drop::Drop](v: T) -> Void {
  }

  fun f() -> Void {
    discard(123)
  }
)");

// A value still owned at the end of its scope is dropped there by the compiler, which runs its type's "drop".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstDestructors,
  test_valid_value_not_dropped_at_scope_exit, R"(
  cls Handle { !public fd: S32 }

  sup Handle ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Handle(fd) = self
    }
  }

  fun f() -> Void {
    let h = Handle(fd=1)
  }
)");

// "drop" consumes, so it cannot be called twice - which is what makes a double release unrepresentable rather than
// something a drop flag has to prevent at runtime.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstDestructors,
  test_invalid_drop_called_twice,
  SppUninitializedMemoryUseError, R"(
  cls Handle { !public fd: S32 }

  sup Handle ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Handle(fd) = self
    }
  }

  fun f() -> Void {
    let h = Handle(fd=1)
    drop(h)
    drop(h)
  }
)");

// "drop" called from inside a "drop" method, on an attribute recovered by destructuring "self". The method's own
// declaration lowers into a mock constant named "drop" in the enclosing "sup" scope, and the call still has to reach
// the free function rather than that mock - the shape every composite "Drop" in the standard library is written in.
//
// Note this does *not* cover the module-scope resolution fix in "overload_resolution". Reproducing that needs the
// import written above the declarations, which a test snippet cannot have: the prelude's imports come after the
// snippet's own members, and writing "use std::mem::ops::drop" here would duplicate it, which is itself an error (see
// "test_invalid_use_variable_statement_duplicate_of_prelude"). That fix is only observable in the standard library.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstDestructors,
  test_valid_drop_called_on_attribute_inside_drop_method, R"(
  use std::ops::drop::Drop

  cls Inner { }
  cls Outer { inner: Inner }

  sup Inner ext Drop {
    fun drop(self) -> Void {
      let Inner() = self
    }
  }

  sup Outer ext Drop {
    fun drop(self) -> Void {
      let Outer(inner) = self
      drop(inner)
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_valid_drop_of_a_tuple_of_droppables, R"(
  cls Handle { !public fd: S32 }

  sup Handle ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Handle(fd) = self
    }
  }

  fun main() -> Void {
    let t = (Handle(fd=1), Handle(fd=2))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_valid_drop_of_an_array_of_droppables, R"(
  cls Handle { !public fd: S32 }

  sup Handle ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Handle(fd) = self
    }
  }

  fun main() -> Void {
    let a = [Handle(fd=1), Handle(fd=2)]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_valid_drop_of_a_nested_tuple, R"(
  cls Handle { !public fd: S32 }

  sup Handle ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Handle(fd) = self
    }
  }

  fun main() -> Void {
    let t = ((Handle(fd=1), Handle(fd=2)), Handle(fd=3))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_valid_drop_of_a_class_holding_a_tuple_and_an_array, R"(
  cls Handle { !public fd: S32 }

  cls Holder {
    !public pair: (Handle, Handle)
    !public many: std::array::Arr[Handle, 2_uz]
  }

  sup Handle ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Handle(fd) = self
    }
  }

  fun main() -> Void {
    let h = Holder(pair=(Handle(fd=1), Handle(fd=2)), many=[Handle(fd=3), Handle(fd=4)])
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_valid_drop_of_a_tuple_and_array_of_copyables, R"(
  fun main() -> Void {
    let t = (1_u32, 2_u32)
    drop(t)
    let a = [1_u32, 2_u32]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstDestructors,
  test_invalid_partial_move_out_of_a_value_with_a_destructor,
  SppPartialMoveOfDestructibleValueError, R"(
  cls Holder { !public val: Str }

  sup Holder ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Holder(val) = self
      drop(val)
    }
  }

  sup Holder {
    fun take(self) -> Str {
      ret self.val
    }
  }
)");

// A method called "drop" that takes more than "self" is no destructor, so
// "self" is an ordinary value in it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstDestructors,
  test_invalid_partial_move_in_a_method_only_named_drop,
  SppPartialMoveOfDestructibleValueError, R"(
  cls Holder { !public val: Str }

  sup Holder ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Holder(val) = self
      std::mem::ops::drop(val)
    }
  }

  sup Holder {
    fun drop(self, k: S32) -> Str {
      ret self.val
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstDestructors,
  test_valid_destructure_of_a_value_with_a_destructor, R"(
  cls Holder { !public val: Str }

  sup Holder ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Holder(val) = self
    }
  }

  sup Holder {
    fun take(self) -> Str {
      let Holder(val) = self
      ret val
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstDestructors,
  test_valid_partial_move_out_of_a_value_with_no_destructor, R"(
  cls Plain { !public val: Str }

  sup Plain {
    fun take(self) -> Str {
      ret self.val
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstDestructors,
  test_valid_partial_move_leaving_only_copyable_parts, R"(
  cls Big { !public sign: Bool
            !public data: Str }

  sup Big {
      fun combine(self, that: Big) -> Str {
          let d = self.data
          let s = self.sign and that.sign
          ret d
      }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_valid_drop_of_a_value_with_a_destructor, R"(
  cls Holder { !public val: Str }

  sup Holder ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Holder(val) = self
    }
  }

  fun main() -> Void {
    let h = Holder(val=Str::new())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_valid_partial_move_out_of_a_value_with_a_destructor_then_repaired, R"(
  cls Holder { !public val: Str }

  sup Holder ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Holder(val) = self
    }
  }

  fun main() -> Void {
    let mut h = Holder(val=Str::new())
    let v = h.val
    drop(v)
    h.val = Str::new()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_invalid_partial_move_out_of_a_value_with_a_destructor_never_repaired,
  SppPartialMoveOfDestructibleValueError, R"(
  cls Holder { !public val: Str }

  sup Holder ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Holder(val) = self
      drop(val)
    }
  }

  fun main() -> Void {
    let mut h = Holder(val=Str::new())
    let v = h.val
    drop(v)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_valid_partial_move_repaired_but_value_never_consumed, R"(
  cls Holder { !public val: Str }

  sup Holder ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Holder(val) = self
    }
  }

  fun main() -> Void {
    let mut h = Holder(val=Str::new())
    let v = h.val
    drop(v)
    h.val = Str::new()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_invalid_partial_move_out_of_a_nested_value_with_a_destructor,
  SppPartialMoveOfDestructibleValueError, R"(
  cls Inner { !public val: Str }
  cls Outer { !public inner: Inner }

  sup Inner ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Inner(val) = self
      drop(val)
    }
  }

  fun main() -> Void {
    let mut o = Outer(inner=Inner(val=Str::new()))
    let v = o.inner.val
    drop(v)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_valid_whole_nested_field_with_a_destructor_moved_out, R"(
  cls Inner { !public val: Str }
  cls Outer { !public inner: Inner }

  sup Inner ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Inner(val) = self
    }
  }

  fun main() -> Void {
    let o = Outer(inner=Inner(val=Str::new()))
    let i = o.inner
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_valid_nested_partial_move_then_repaired, R"(
  cls Inner { !public val: Str }
  cls Outer { !public inner: Inner }

  fun main() -> Void {
    let mut o = Outer(inner=Inner(val=Str::new()))
    let v = o.inner.val
    drop(v)
    o.inner.val = Str::new()
    let i = o.inner
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_valid_nested_partial_move_of_a_destructible_value_then_repaired, R"(
  cls Inner { !public val: Str }
  cls Outer { !public inner: Inner }

  sup Inner ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Inner(val) = self
    }
  }

  fun main() -> Void {
    let mut o = Outer(inner=Inner(val=Str::new()))
    let v = o.inner.val
    drop(v)
    o.inner.val = Str::new()
    let i = o.inner
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstDestructors,
  test_valid_drop_beside_unrelated_methods_named_drop, R"(
  cls Handle { !public fd: S32 }
  sup Handle {
    !public
    fun drop(&self, extra: S32) -> S32 { ret extra }
  }
  sup Handle ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Handle(fd) = self
    }
  }
  cls Handle2 { !public fd: S32 }
  sup Handle2 {
    !public
    fun drop(self, extra: S32) -> Void {
      let Handle2(fd) = self
    }
  }
  sup Handle2 ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Handle2(fd) = self
    }
  }
  fun f() -> Void {
    let h = Handle(fd=1)
    let n = h.drop(1)
    h.drop()
    let h2 = Handle2(fd=1)
    h2.drop(5)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_invalid_partial_move_out_of_a_value_with_a_destructor_on_one_branch,
  SppPartialMoveOfDestructibleValueError, R"(
  cls Holder {
    !public a: Str
    !public b: Str
  }

  sup Holder ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Holder(a, b) = self
    }
  }

  fun f(h: Holder, c: Bool) -> Void {
    case c of {
      == true { let x = h.a }
      else { }
    }
  }

  fun main() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_NO_MAIN(
  TestAstDestructors,
  test_invalid_partial_move_out_of_a_value_with_a_destructor_on_one_branch_then_overwritten,
  SppPartialMoveOfDestructibleValueError, R"(
  cls Holder {
    !public a: Str
    !public b: Str
  }

  sup Holder ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Holder(a, b) = self
    }
  }

  fun f(c: Bool) -> Void {
    let mut h = Holder(a=Str::new(), b=Str::new())
    case c of {
      == true { let x = h.a }
      else { }
    }
    h = Holder(a=Str::new(), b=Str::new())
  }

  fun main() -> Void { }
)");
