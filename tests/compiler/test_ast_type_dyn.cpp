#include "test_macros.hpp"

// "dyn W" is written for "std::dynamic::Dyn[W]" (.triages/docs_open/dyn-dispatch-design.md, Decision 1). The semantic
// tests need SPP-STL's "std::dynamic" module, so they are red against a std that predates it.

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_behind_a_borrow, R"(
  cls Widget { }
  fun f(w: &dyn Widget) -> Void { }
  fun g(w: &mut dyn Widget) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_namespaced, R"(
  fun f(w: &dyn std::string::Str) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_as_a_generic_argument, R"(
  cls Widget { }
  fun f(w: &Single[dyn Widget]) -> Void { }
)");

// Red until phase 6 of the design: dropping the parameter instantiates "Single[Dyn[W]]::drop", whose "self.read()"
// returns the "dyn" value by value (E133). It passes once "Single" destroys its value with "drop_pointee" and that reads
// the vtable for a "dyn" pointee.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_owned_by_a_smart_pointer, R"(
  cls Widget { }
  fun f(w: Single[dyn Widget]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_is_the_std_type, R"(
  cls Widget { }
  fun f(w: &dyn Widget) -> Void {
    let x: &std::dynamic::Dyn[Widget] = w
  }
)");

// A "dyn" type has no size, so a written type that is or holds one by value is refused (E133): a variable, a field, a
// parameter, a return. A type substituted into a generic is refused where it is used: a call, a field.

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_by_value_parameter,
  SppUnsizedTypeByValueError, R"(
  cls Widget { }
  fun f(w: dyn Widget) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_substituted_into_an_uncalled_by_value_method, R"(
  cls Widget { }
  cls Box[T] { }
  sup [T] Box[T] {
    !public
    fun put(&self, v: T) -> Void { }
    !public
    fun peek(&self) -> S32 { ret 1 }
  }
  fun f(b: &Box[dyn Widget]) -> S32 { ret b.peek() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_behind_an_uninitialized_smart_pointer, R"(
  cls Widget { }
  fun f() -> Void {
    let s: Single[dyn Widget]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_variable,
  SppUnsizedTypeByValueError, R"(
  cls Widget { }
  fun f() -> Void {
    let w: dyn Widget
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_tuple_element_variable,
  SppUnsizedTypeByValueError, R"(
  cls Widget { }
  fun f() -> Void {
    let t: (dyn Widget, S32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_class_field,
  SppUnsizedTypeByValueError, R"(
  cls Widget { }
  cls Holder {
    w: dyn Widget
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_substituted_into_a_class_field,
  SppUnsizedTypeByValueError, R"(
  cls Widget { }
  cls Box[T] {
    v: T
  }
  fun f(b: &Box[dyn Widget]) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_object_initializer,
  SppUnsizedTypeByValueError, R"(
  cls Widget { }
  fun f() -> Void {
    let w = std::dynamic::Dyn[Widget]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_returned_by_value,
  SppUnsizedTypeByValueError, R"(
  cls Widget { }
  fun make() -> dyn Widget { ret make() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_size_of,
  SppUnsizedTypeByValueError, R"(
  cls Widget { }
  fun f() -> Void {
    let s = std::mem::ops::size_of[dyn Widget]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_align_of_a_holder,
  SppUnsizedTypeByValueError, R"(
  cls Widget { }
  fun f() -> Void {
    let a = std::mem::ops::align_of[(dyn Widget, S32)]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_size_of_in_a_generic_body,
  SppUnsizedTypeByValueError, R"(
  cls Widget { }
  fun sz[T]() -> USize { ret std::mem::ops::size_of[T]() }
  fun f() -> Void {
    let s = sz[dyn Widget]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_copied_out_of_a_borrow,
  SppNonCopyableTypeError, R"(
  cls Widget { }
  fun f(w: &dyn Widget) -> Void { let x = w@ }
)");

// A method called on a "dyn" value resolves against the type it is written over, and only that type's methods: what
// a subtype adds is unknown. The call goes through the receiver's vtable (P5.4). A field cannot be read through a "dyn"
// type at all (E134).

#define DYN_WIDGETS R"(
  cls Base { }
  sup Base {
    !public
    fun base_id(&self) -> S32 { ret 0 }
  }
  cls Widget {
    !public name: S32
  }
  sup Widget ext Base { }
  sup Widget {
    !public !virtual_method
    fun id(&self) -> S32 { ret 1 }
    !public
    fun set(&mut self) -> Void { }
  }
  cls Label { }
  sup Label ext Widget { }
  sup Label {
    !public
    fun label_only(&self) -> S32 { ret 3 }
  }
)"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_dyn_method_call_resolves_against_the_declared_type, DYN_WIDGETS R"(
  fun f(w: &dyn Widget) -> S32 { ret w.id() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_dyn_method_call_reaches_an_inherited_method, DYN_WIDGETS R"(
  fun f(w: &dyn Widget) -> S32 { ret w.base_id() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_dyn_method_call_through_a_mutable_borrow, DYN_WIDGETS R"(
  fun f(w: &mut dyn Widget) -> Void { w.set() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_dyn_method_call_of_an_abstract_method, R"(
  cls Shape { }
  sup Shape {
    !public !abstract_method
    fun area(&self) -> S32 { }
  }
  fun f(s: &dyn Shape) -> S32 { ret s.area() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_dyn_method_call_over_a_generic_type, R"(
  cls Holder[T] { }
  sup [T] Holder[T] {
    !public
    fun size(&self) -> S32 { ret 1 }
  }
  fun f(h: &dyn Holder[S32]) -> S32 { ret h.size() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_method_unknown,
  SppIdentifierUnknownError, DYN_WIDGETS R"(
  fun f(w: &dyn Widget) -> S32 { ret w.nope() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_method_only_a_subtype_declares,
  SppIdentifierUnknownError, DYN_WIDGETS R"(
  fun f(w: &dyn Widget) -> S32 { ret w.label_only() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_field_access,
  SppDynFieldAccessError, DYN_WIDGETS R"(
  fun f(w: &dyn Widget) -> S32 { ret w.name }
)");

// A "dyn" value is not taken apart by a pattern either: its fields' places depend on its real type, and a pattern
// naming a derived type would be a downcast the "case" does not make ("std::dynamic::downcast_ref" does).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_destructured_by_its_own_type,
  SppDynFieldAccessError, DYN_WIDGETS R"(
  fun f(w: &dyn Widget) -> S32 {
    case w of {
      is &Widget(name) { ret name }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_destructured_by_a_derived_type,
  SppDynFieldAccessError, DYN_WIDGETS R"(
  fun f(w: &dyn Widget) -> S32 {
    case w of {
      is &Label(..) { ret 1 }
      else { ret 0 }
    }
  }
)");

#undef DYN_WIDGETS

// "dyn W" meets what "W" meets ("fun f[T: W]" accepts "T = dyn W", inferred or written), so one generic signature
// serves both, except "Copy" (no size to copy) and "ThreadSafe" (the real type is not known). A call through "T" in
// the body is a call through "dyn".

#define DYN_BOUND_WIDGETS R"(
  cls Base { }
  sup Base {
    !public
    fun base_id(&self) -> S32 { ret 0 }
  }
  cls Widget { }
  sup Widget ext Base { }
  sup Widget ext std::copy::Copy { }
  sup Widget {
    !public !virtual_method
    fun id(&self) -> S32 { ret 1 }
  }
  cls Other { }
)"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_meets_its_own_bound_inferred, DYN_BOUND_WIDGETS R"(
  fun f[T: Widget](w: &T) -> Void { }
  fun g(w: &dyn Widget) -> Void { f(w) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_meets_its_own_bound_written, DYN_BOUND_WIDGETS R"(
  fun f[T: Widget](w: &T) -> Void { }
  fun g(w: &dyn Widget) -> Void { f[dyn Widget](w) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_meets_a_bound_its_type_extends, DYN_BOUND_WIDGETS R"(
  fun f[T: Base](w: &T) -> Void { }
  fun g(w: &dyn Widget) -> Void { f(w) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_meets_a_class_parameter_bound, DYN_BOUND_WIDGETS R"(
  cls Holder[T: Widget] { }
  fun g(h: &Holder[dyn Widget]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_of_an_abstract_type_meets_its_bound, R"(
  cls Shape { }
  sup Shape {
    !public !abstract_method
    fun area(&self) -> S32 { }
  }
  fun f[T: Shape](s: &T) -> Void { }
  fun g(s: &dyn Shape) -> Void { f(s) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_dyn_call_through_a_bound_parameter, DYN_BOUND_WIDGETS R"(
  fun f[T: Widget](w: &T) -> S32 { ret w.base_id() }
  fun g(w: &dyn Widget) -> S32 { ret f(w) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_against_an_unrelated_bound,
  SppFunctionCallNoValidSignaturesError, DYN_BOUND_WIDGETS R"(
  fun f[T: Other](w: &T) -> Void { }
  fun g(w: &dyn Widget) -> Void { f(w) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_against_an_unrelated_class_parameter_bound,
  SppGenericConstraintError, DYN_BOUND_WIDGETS R"(
  cls Holder[T: Other] { }
  fun g(h: &Holder[dyn Widget]) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_against_a_copy_bound,
  SppFunctionCallNoValidSignaturesError, DYN_BOUND_WIDGETS R"(
  fun f[T: std::copy::Copy](w: &T) -> Void { }
  fun g(w: &dyn Widget) -> Void { f(w) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_against_a_thread_safe_bound,
  SppFunctionCallNoValidSignaturesError, DYN_BOUND_WIDGETS R"(
  fun f[T: std::threading::safe::ThreadSafe](w: &T) -> Void { }
  fun g(w: &dyn Widget) -> Void { f(w) }
)");

#undef DYN_BOUND_WIDGETS

// A method no vtable slot can hold cannot be called through a "dyn" type (E135): one taking "self" by value, with
// generic parameters of its own, naming "Self" in a parameter, or returning "Self" (alone or nested). Raised at the
// call, so the method stays callable on a real type; through a generic body, the instantiation site is shown too.

#define DYN_UNSAFE_WIDGETS R"(
  cls Widget { }
  sup Widget {
    !public
    fun same(&self, other: &Self) -> Bool { ret true }
    !public
    fun each[F](&self, f: F) -> Void { }
    !public
    fun at[cmp n: U32](&self) -> S32 { ret 1 }
    !public
    fun consume(self) -> Void { }
    !public
    fun copy_out(&self) -> Self { ret Widget() }
    !public
    fun all(&self) -> Vec[Self] { ret Vec[Self]::new() }
    !public
    fun opt(&self, x: S32 = 1) -> S32 { ret x }
  }
)"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_call_naming_self_in_a_parameter,
  SppDynCallNotDispatchableError, DYN_UNSAFE_WIDGETS R"(
  fun g(w: &dyn Widget, o: &Widget) -> Bool { ret w.same(o) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_call_with_method_generics,
  SppDynCallNotDispatchableError, DYN_UNSAFE_WIDGETS R"(
  fun g(w: &dyn Widget) -> Void { w.each(1) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_call_with_method_comp_generics,
  SppDynCallNotDispatchableError, DYN_UNSAFE_WIDGETS R"(
  fun g(w: &dyn Widget) -> S32 { ret w.at[1_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_call_taking_self_by_value,
  SppDynCallNotDispatchableError, DYN_UNSAFE_WIDGETS R"(
  fun g(w: &dyn Widget) -> Void { w.consume() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_call_returning_self,
  SppDynCallNotDispatchableError, DYN_UNSAFE_WIDGETS R"(
  fun g(w: &dyn Widget) -> Void { let c = w.copy_out() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_call_returning_self_nested,
  SppDynCallNotDispatchableError, DYN_UNSAFE_WIDGETS R"(
  fun g(w: &dyn Widget) -> Void { let c = w.all() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_call_through_a_generic_body,
  SppDynCallNotDispatchableError, DYN_UNSAFE_WIDGETS R"(
  fun do_smth[T: Widget](w: &T) -> Void { let c = w.copy_out() }
  fun g(w: &dyn Widget) -> Void { do_smth(w) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_unsafe_method_called_on_the_real_type, DYN_UNSAFE_WIDGETS R"(
  fun do_smth[T: Widget](w: &T) -> Void { let c = w.copy_out() }
  fun g(w: &Widget) -> Void { do_smth(w) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_dyn_call_with_an_optional_parameter, DYN_UNSAFE_WIDGETS R"(
  fun g(w: &dyn Widget) -> S32 { ret w.opt() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_dyn_call_using_the_types_own_generic_parameter, R"(
  cls Holder[T] { }
  sup [T] Holder[T] {
    !public
    fun get(&self, x: T) -> S32 { ret 1 }
  }
  fun f(h: &dyn Holder[S32]) -> S32 { ret h.get(1) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_of_a_generic_type_missing_arguments,
  SppGenericParameterNotInferredError, R"(
  cls Holder[T] { }
  fun f(h: &dyn Holder) -> Void { }
)");

#undef DYN_UNSAFE_WIDGETS

// A borrow of a "dyn" type lowers to "{data, vtable}" wherever a borrow is lowered (P5.3): these compile and verify
// every place one travels before any can be made (P5.1).

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_borrow_passed_on, R"(
  cls Widget { }
  fun g(w: &dyn Widget, m: &mut dyn Widget) -> Void { }
  fun f(w: &dyn Widget, m: &mut dyn Widget) -> Void {
    let v = w
    g(v, m)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_borrow_into_a_generic_function, R"(
  cls Widget { }
  fun g[T: Widget](w: &T) -> Void { }
  fun f(w: &dyn Widget) -> Void { g(w) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_borrow_yielded_by_a_generator, R"(
  cls Widget { }
  fun g(w: &dyn Widget) -> Void { }
  cor y(a: &dyn Widget, b: &dyn Widget) -> Gen[&dyn Widget] {
    gen a
    gen b
  }
  fun f(a: &dyn Widget, b: &dyn Widget) -> Void {
    loop x in y(a, b) { g(x) }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_dyn_borrow_captured_by_a_closure, R"(
  cls Widget { }
  fun f(w: &dyn Widget) -> Void {
    let c = |caps w| { }
    c()
  }
)");

// A borrow of a type meeting the bound "W" coerces into a borrow of "dyn W" (P5.1): the address beside the type's
// vtable for "W" (P5.2), whose slots are that type's copies - its overrides, else the inherited methods pinned to it.
// Borrow conventions narrow as for any borrow: "&mut" into "&", never "&" into "&mut".

#define DYN_COERCE_WIDGETS R"(
  cls Base { }
  sup Base {
    !public
    fun base_id(&self) -> S32 { ret 0 }
  }
  cls Widget {
    !public size: S32
  }
  sup Widget ext Base { }
  sup Widget {
    !public !virtual_method
    fun id(&self) -> S32 { ret 1 }
    !public
    fun name_len(&self) -> S32 { ret self.size }
  }
  cls Label {
    !public text: S32
  }
  sup Label ext Widget {
    fun id(&self) -> S32 { ret 2 }
  }
  cls Other { }
)"

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_coerce_a_borrow, DYN_COERCE_WIDGETS R"(
  fun show(w: &dyn Widget) -> Void { }
  fun main() -> Void {
    let l = Label(text=7)
    show(&l)
    let w = Widget(size=3)
    show(&w)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_coerce_in_a_generic_body, DYN_COERCE_WIDGETS R"(
  fun show(w: &dyn Widget) -> Void { }
  fun pass[T: Widget](x: &T) -> Void { show(x) }
  fun main() -> Void {
    let l = Label(text=7)
    pass(&l)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_coerce_mutable_borrows, DYN_COERCE_WIDGETS R"(
  fun m(w: &mut dyn Widget) -> Void { }
  fun r(w: &dyn Widget) -> Void { }
  fun main() -> Void {
    let mut l = Label(text=7)
    m(&mut l)
    r(&mut l)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_coerce_to_a_base, DYN_COERCE_WIDGETS R"(
  fun r(w: &dyn Base) -> Void { }
  fun main() -> Void {
    let l = Label(text=7)
    r(&l)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_coerce_an_implementation_of_an_abstract_type, R"(
  cls Shape { }
  sup Shape {
    !public !abstract_method
    fun area(&self) -> S32 { }
  }
  cls Sq { }
  sup Sq ext Shape {
    fun area(&self) -> S32 { ret 4 }
  }
  fun r(s: &dyn Shape) -> Void { }
  fun main() -> Void {
    let q = Sq()
    r(&q)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_coerce_a_std_type, R"(
  fun show(v: &dyn Vec[S32]) -> Void { }
  fun main() -> Void {
    let mut v = Vec[S32]::new()
    v.append(1)
    show(&v)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_invalid_dyn_coerce_a_shared_borrow_to_a_mutable_one,
  SppFunctionCallNoValidSignaturesError, DYN_COERCE_WIDGETS R"(
  fun m(w: &mut dyn Widget) -> Void { }
  fun main() -> Void {
    let l = Label(text=7)
    m(&l)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_invalid_dyn_coerce_an_unrelated_type,
  SppFunctionCallNoValidSignaturesError, DYN_COERCE_WIDGETS R"(
  fun r(w: &dyn Widget) -> Void { }
  fun main() -> Void {
    let o = Other()
    r(&o)
  }
)");

#undef DYN_COERCE_WIDGETS

// A "dyn" type is never thread-safe (P5.6): its value's real type is unknown and may be a hazard, so nothing holding
// one crosses threads - "Arc[dyn W]", a closure capturing a "&dyn W". "Arc[W]" and a capture of "&W" are unaffected.

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_held_by_an_arc_is_not_thread_safe,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Widget { }
  fun needs[T: std::threading::safe::ThreadSafe]() -> Void { }
  fun f() -> Void { needs[std::threading::arc::Arc[dyn Widget]]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_static_type_held_by_an_arc_is_thread_safe, R"(
  cls Widget { }
  fun needs[T: std::threading::safe::ThreadSafe]() -> Void { }
  fun f() -> Void { needs[std::threading::arc::Arc[Widget]]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_borrow_captured_into_a_thread,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Widget { }
  fun f(w: &dyn Widget) -> Void {
    let h = std::threading::thread::spawn(|caps w| -> std::void::Void { })
  }
)");

// A "!smart_pointer" class points at its first generic parameter through exactly one "NonNull[T]" attribute and holds
// it nowhere else (E136, P6.1). Such a pointer coerces into one at a "dyn" type, by value only ("Single[Label]" into
// "Single[dyn Widget]"), carries the vtable in its "NonNull" (P6.2), and destroys and frees its value through the
// vtable (P6.3): any type has a destructor helper, so no "Drop" bound is needed (the design's P6.4 dropped).

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeDynAst,
  test_valid_smart_pointer_layout, R"(
  use std::annotations::smart_pointer
  use std::mem::pointer::NonNull
  !smart_pointer
  cls MyPtr[T] {
    p: NonNull[T]
    n: S32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_smart_pointer_without_a_holder,
  SppSmartPointerLayoutError, R"(
  use std::annotations::smart_pointer
  !smart_pointer
  cls MyPtr[T] {
    n: S32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_smart_pointer_with_two_holders,
  SppSmartPointerLayoutError, R"(
  use std::annotations::smart_pointer
  use std::mem::pointer::NonNull
  !smart_pointer
  cls MyPtr[T] {
    a: NonNull[T]
    b: NonNull[T]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_smart_pointer_holding_the_pointee_by_value,
  SppSmartPointerLayoutError, R"(
  use std::annotations::smart_pointer
  !smart_pointer
  cls MyPtr[T] {
    a: T
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_smart_pointer_holding_the_pointee_elsewhere,
  SppSmartPointerLayoutError, R"(
  use std::annotations::smart_pointer
  use std::mem::pointer::NonNull
  !smart_pointer
  cls MyPtr[T] {
    a: NonNull[T]
    b: Vec[T]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_smart_pointer_pointee_not_first,
  SppSmartPointerLayoutError, R"(
  use std::annotations::smart_pointer
  use std::mem::pointer::NonNull
  !smart_pointer
  cls MyPtr[A, T] {
    a: NonNull[T]
  }
)");

#define DYN_OWNED_WIDGETS R"(
  cls Widget {
    !public size: S32
  }
  sup Widget {
    !public !virtual_method
    fun id(&self) -> S32 { ret 1 }
  }
  cls Label {
    !public text: Str
  }
  sup Label ext Widget {
    fun id(&self) -> S32 { ret 2 }
  }
  cls Tracked {
    !public hits: std::rc::rc::Rc[std::threading::atomic::Atom[USize]]
  }
  sup Tracked ext Widget {
    fun id(&self) -> S32 { ret 3 }
  }
  sup Tracked ext std::ops::drop::Drop {
    fun drop(self) -> Void {
      let Tracked(hits, size) = self
      let old = hits.fetch_add(1_uz)
    }
  }
)"

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_owned_coerced_called_and_destroyed, DYN_OWNED_WIDGETS R"(
  fun id_of(w: Single[dyn Widget]) -> S32 { ret w.id() }
  fun main() -> Void {
    let a = id_of(Single::new(Label(size=1, text=Str::from("a"))))
    let hits = std::rc::rc::Rc::new(std::threading::atomic::Atom::new(0_uz))
    let b = id_of(Single::new(Tracked(hits=hits.clone(), size=0)))
    std::debug::assert(hits.load() == 1_uz, "destroyed once, through the vtable")
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_owned_in_a_collection, DYN_OWNED_WIDGETS R"(
  fun total(ws: &Vec[Single[dyn Widget]]) -> S32 {
    let mut sum = 0
    loop w in ws.iter_ref() { sum += w.id() }
    ret sum
  }
  fun main() -> Void {
    let mut ws = Vec[Single[dyn Widget]]::new()
    ws.append(Single::new(Label(size=1, text=Str::from("a"))))
    ws.append(Single::new(Widget(size=2)))
    let t = total(&ws)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_shared_by_an_rc, DYN_OWNED_WIDGETS R"(
  fun shared_id(r: std::rc::rc::Rc[dyn Widget]) -> S32 { ret r.id() }
  fun main() -> Void {
    let r = std::rc::rc::Rc::new(Label(size=4, text=Str::from("a")))
    let i = shared_id(r.clone())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_invalid_dyn_owned_coerced_through_a_borrow,
  SppFunctionCallNoValidSignaturesError, DYN_OWNED_WIDGETS R"(
  fun look(w: &Single[dyn Widget]) -> Void { }
  fun main() -> Void {
    let s = Single::new(Label(size=1, text=Str::from("a")))
    look(&s)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_invalid_dyn_owned_coerced_from_an_unrelated_type,
  SppFunctionCallNoValidSignaturesError, DYN_OWNED_WIDGETS R"(
  cls Other { }
  fun take(w: Single[dyn Widget]) -> Void { }
  fun main() -> Void {
    take(Single::new(Other()))
  }
)");

#undef DYN_OWNED_WIDGETS

// Upcasting (P7.2): a borrow or smart pointer of "dyn Label" fits where one of "dyn Widget" is wanted when
// "Label: Widget", reading the supertype's vtable from the slot the value's own vtable holds for it. Never down, and
// never to an unrelated "dyn" type.

#define DYN_UPCAST_WIDGETS R"(
  cls Base { }
  sup Base {
    !public !virtual_method
    fun base_id(&self) -> S32 { ret 0 }
  }
  cls Widget {
    !public size: S32
  }
  sup Widget ext Base {
    fun base_id(&self) -> S32 { ret 10 }
  }
  cls Label {
    !public text: Str
  }
  sup Label ext Widget { }
  cls Other { }
)"

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_upcast_a_borrow, DYN_UPCAST_WIDGETS R"(
  fun as_base(b: &dyn Base) -> S32 { ret b.base_id() }
  fun widget_to_base(w: &dyn Widget) -> S32 { ret as_base(w) }
  fun main() -> Void {
    let l = Label(size=1, text=Str::from("a"))
    let i = widget_to_base(&l)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_upcast_an_owned_pointer, DYN_UPCAST_WIDGETS R"(
  fun owned_base(b: Single[dyn Base]) -> S32 { ret b.base_id() }
  fun owned_widget_to_base(w: Single[dyn Widget]) -> S32 { ret owned_base(w) }
  fun main() -> Void {
    let i = owned_widget_to_base(Single::new(Label(size=3, text=Str::from("b"))))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_upcast_to_an_unrelated_type,
  SppFunctionCallNoValidSignaturesError, DYN_UPCAST_WIDGETS R"(
  fun o(x: &dyn Other) -> Void { }
  fun f(w: &dyn Widget) -> Void { o(w) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_cast_down_implicitly,
  SppFunctionCallNoValidSignaturesError, DYN_UPCAST_WIDGETS R"(
  fun g(x: &dyn Widget) -> Void { }
  fun f(b: &dyn Base) -> Void { g(b) }
)");

#undef DYN_UPCAST_WIDGETS

#define DYN_DOWNCAST_WIDGETS R"(
  cls Widget { !public size: S32 }
  sup Widget {
    !public !virtual_method
    fun id(&self) -> S32 { ret 1 }
  }
  cls Label { !public text: S32 }
  sup Label ext Widget {
    fun id(&self) -> S32 { ret 2 }
  }
)"

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_downcast_ref_matched_after_binding, DYN_DOWNCAST_WIDGETS R"(
  fun text_of(w: &dyn Widget) -> S32 {
    let r = std::dynamic::downcast_ref[Label](w)
    let got = case r of {
      is &Label(text, ..) { text }
      else { -1 }
    }
    ret got
  }
  fun main() -> Void {
    let l = Label(size=1, text=5)
    let t = text_of(&l)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_downcast_mut_matched_after_binding, DYN_DOWNCAST_WIDGETS R"(
  fun is_label(w: &mut dyn Widget) -> Bool {
    let r = std::dynamic::downcast_mut[Label](w)
    let got = case r of {
      is None() { false }
      else { true }
    }
    ret got
  }
  fun main() -> Void {
    let mut l = Label(size=1, text=5)
    let b = is_label(&mut l)
  }
)");

#undef DYN_DOWNCAST_WIDGETS

#define DYN_OWNED_DOWNCAST_WIDGETS R"(
  cls Widget { !public size: S32 }
  sup Widget {
    !public !virtual_method
    fun id(&self) -> S32 { ret 1 }
  }
  cls Label { !public text: Str }
  sup Label ext Widget {
    fun id(&self) -> S32 { ret 2 }
  }
  cls Other { }
)"

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_downcast_a_single, DYN_OWNED_DOWNCAST_WIDGETS R"(
  fun f(s: Single[dyn Widget]) -> S32 {
    let r = s.downcast[Label]()
    let got = case r of {
      is Pass(val) { 2 }
      is Fail(err) { err.id() }
    }
    ret got
  }
  fun main() -> Void {
    let i = f(Single::new(Label(size=1, text=Str::from("a"))))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(
  TestTypeDynAst,
  test_valid_dyn_downcast_an_rc_and_an_arc, DYN_OWNED_DOWNCAST_WIDGETS R"(
  fun main() -> Void {
    let a: std::rc::rc::Rc[dyn Widget] = std::rc::rc::Rc::new(Label(size=1, text=Str::from("a")))
    let r = a.downcast[Label]()
    let b: std::threading::arc::Arc[dyn Widget] = std::threading::arc::Arc::new(Label(size=1, text=Str::from("a")))
    let s = b.downcast[Widget]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeDynAst,
  test_invalid_dyn_downcast_to_an_unrelated_type,
  SppFunctionCallNoValidSignaturesError, DYN_OWNED_DOWNCAST_WIDGETS R"(
  fun f(s: Single[dyn Widget]) -> Void {
    let r = s.downcast[Other]()
  }
)");

#undef DYN_OWNED_DOWNCAST_WIDGETS
