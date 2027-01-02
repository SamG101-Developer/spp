module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.function_call_argument_group_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.call_loans;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.loan_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.order_utils;
import spp.analyse.utils.regions;
import spp.analyse.utils.type_predicates;
import spp.asts.convention_ast;
import spp.asts.coroutine_prototype_ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_keyword_ast;
import spp.asts.function_call_argument_positional_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.unary_expression_ast;
import spp.asts.unary_expression_operator_ast;
import spp.asts.unary_expression_operator_async_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.mixins.orderable_ast;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
auto spp::asts::FunctionCallArgumentGroupAst::NewEmpty() -> Unique<FunctionCallArgumentGroupAst> {
  // Empty ast.
  return MakeUnique<FunctionCallArgumentGroupAst>(
    nullptr, decltype(Args)(), nullptr);
}

spp::asts::FunctionCallArgumentGroupAst::FunctionCallArgumentGroupAst(
  const lex::Token tok_l,
  decltype(Args) &&args,
  const lex::Token tok_r) :
  TokL(tok_l),
  Args(std::move(args)),
  TokR(tok_r) {
}

spp::asts::FunctionCallArgumentGroupAst::~FunctionCallArgumentGroupAst() = default;

auto spp::asts::FunctionCallArgumentGroupAst::PosStart() const -> std::size_t {
  // Use the "(" token.
  return TokL != nullptr ? TokL.PosStart() : Args.empty() ? 0 : Args.front()->PosStart();
}

auto spp::asts::FunctionCallArgumentGroupAst::PosEnd() const -> std::size_t {
  // Use the ")" token.
  return TokR != nullptr ? TokR.PosEnd() : Args.empty() ? 0 : Args.back()->PosEnd();
}

auto spp::asts::FunctionCallArgumentGroupAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<FunctionCallArgumentGroupAst>(
    TokL,
    AstCloneVec(Args),
    TokR);
}

auto spp::asts::FunctionCallArgumentGroupAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW("(");
  SPP_STRING_EXTEND(Args, ", ");
  SPP_STRING_APPEND_RAW(")");
  SPP_STRING_END;
}

auto spp::asts::FunctionCallArgumentGroupAst::IsVoidArg(
  FunctionCallArgumentAst const &arg, ScopeManager &sm,
  CompilerMetaData &meta) -> bool {
  IMPORT_UTILS;
  // As for a parameter ("IsVoidParam"): a borrow of a "Void" is a
  // value, whether made here ("f(&x)") or held ("f(r)").
  if (arg.Conv != nullptr) { return false; }
  const auto ref = arg.Val->InferTypeRef(sm, meta);
  return not ref.IsBorrowed() and type_predicates::IsTypeVoid(ref, *sm.CurrentScope);
}

auto spp::asts::FunctionCallArgumentGroupAst::GetAllArgs() const -> Vec<FunctionCallArgumentAst*> {
  // Filter by casting.
  auto out = Vec<FunctionCallArgumentAst*>();
  for (auto const &arg : Args) {
    out.emplace_back(arg.get());
  }
  return out;
}

auto spp::asts::FunctionCallArgumentGroupAst::GetKeywordArgs() const -> Vec<FunctionCallArgumentKeywordAst*> {
  // Filter by casting.
  auto out = Vec<FunctionCallArgumentKeywordAst*>();
  for (auto const &arg : Args) {
    if (auto *kw_arg = arg->To<FunctionCallArgumentKeywordAst>(); kw_arg != nullptr) {
      out.emplace_back(kw_arg);
    }
  }
  return out;
}

auto spp::asts::FunctionCallArgumentGroupAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  IMPORT_UTILS;

  // Check there are no duplicate argument names.
  const auto arg_names = GetKeywordArgs()
    | genex::views::transform([](auto const &x) { return x->Name.get(); })
    | genex::to<Vec>()
    | genex::views::duplicates({}, genex::meta::deref)
    | genex::to<Vec>();

  RaiseIf<SppIdentifierDuplicateError>(
    not arg_names.empty(),
    ERR_ARGS(*arg_names[0], *arg_names[1], "keyword function-argument"));

  // Check the arguments are in the correct order.
  const auto unordered_args = order_utils::DoOrderArgs(Args
    | genex::views::ptr
    | genex::views::cast_dynamic<mixins::OrderableAst*>
    | genex::to<Vec>());

  RaiseIf<SppOrderInvalidError>(
    not unordered_args.empty(),
    ERR_ARGS(unordered_args[1].first, *unordered_args[1].second, unordered_args[0].first, *unordered_args[0].second));

  // Expand tuple-expansion arguments ("..tuple" => "tuple.0, tuple.1, ..."), into a new list, so a later spread is
  // found where it now is. The convention the spread is written with is given to every element ("&..t" is "&t.0,
  // &t.1"); a plain spread of a borrowed tuple reads each element through the borrow, which the memory checks hold to
  // what a read through a borrow may do. An open tuple (a template's variadic parameter "..b", or comp pack "..n") stays a
  // spread: the call resolves it per pack length ("PostfixExpressionOperatorFunctionCallAst::_ResolveOpenSpread"), and each
  // instance, where it is a tuple, expands it here.
  auto expanded_args = Vec<Unique<FunctionCallArgumentAst>>();
  auto temps = Vec<Shared<LetStatementInitializedAst>>();
  expanded_args.reserve(Args.size());
  for (auto &arg : Args) {
    const auto pos_arg = arg->To<FunctionCallArgumentPositionalAst>();
    auto spread = pos_arg != nullptr and pos_arg->TokUnpack != nullptr
      ? expr_utils::ExpandTupleSpread(*arg->Val, pos_arg->TokUnpack, sm, meta)
      : Nullopt;
    if (not spread.has_value()) {
      expanded_args.emplace_back(std::move(arg));
      continue;
    }
    if (spread->Temp != nullptr) { temps.emplace_back(std::move(spread->Temp)); }
    for (auto &elem : spread->Elems) {
      expanded_args.emplace_back(MakeUnique<FunctionCallArgumentPositionalAst>(
        AstClone(arg->Conv), nullptr, std::move(elem)));
    }
  }
  Args = std::move(expanded_args);
  if (not temps.empty()) { meta.Facts->Lower(*this, {nullptr, std::move(temps)}); }

  // Analyse the arguments. The immutability/borrow mutation
  // checks are deferred to the memory check, because the "self" argument's
  // convention (for method calls) is only applied after overload
  // resolution.
  for (auto const &[i, arg] : Args | genex::views::enumerate) {
    // What the call's own result goes into is no target of an argument's:
    // its parameter is.
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    const auto expected = i < ExpectedTypes.size() ? ExpectedTypes[i] : nullptr;
    SPP_RETURN_TYPE_OVERLOAD_HELPER(arg->Val.get()) { meta.ReturnTypeOverloadResolverType = expected; }
    else if (expected != nullptr) { meta.AssignmentTargetType = expected->ViewIn(*sm.CurrentScope); }
    arg->Analyse(sm, meta);
  }
}

auto spp::asts::FunctionCallArgumentGroupAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  CheckMemoryFor(Nullopt, sm, meta);
}

auto spp::asts::FunctionCallArgumentGroupAst::CheckMemoryFor(
  Opt<PostfixExpressionOperatorFunctionCallAst&> call, ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  const auto _build = memory_state::ValueBuild(*sm.CurrentScope);

  // An empty tuple spread has no argument to be evaluated by.
  Ast::CheckMemory(sm, meta);

  // If the target is a coroutine, or the target is called
  // as "async", then pins are required.
  auto target = call.has_value() ? call->ResolvedProto(meta) : nullptr;
  const auto is_target_coro = target != nullptr and target->IsCoroutine();
  const auto pins_required = (call.has_value() and call->IsAsync(meta)) or is_target_coro;

  // The law of exclusivity: what the arguments borrow is held by the call while it runs, then by what can have kept it.
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  auto call_loans = call_loans::CallLoans(*this, pins_required, sm, meta);
  if (const auto callee = call.has_value() ? call->IndirectCallee(meta) : Nullopt; callee.has_value()) {
    call_loans.HoldCallee(*callee->first, callee->second);
  }

  for (auto *const arg : call.has_value() ? call->ArgsAsRun(meta) : GetAllArgs()) {
    const auto is_receiver = call.has_value() and call->IsReceiverArg(*arg, meta);

    // A drop ends the value it is given, and with it every loan the value holds ("drop_utils::EndsArgument"). They end
    // before the argument is read: dropping frees a frame or an environment without using what it borrowed, so a
    // conflict recorded on one of those loans is not a use, and the holder, holding nothing, can be moved into it.
    if (target != nullptr and arg->Val->To<IdentifierAst>() != nullptr
      and drop_utils::EndsArgument(*target, *arg, is_receiver, sm, meta)) {
      if (auto *const held = sm.CurrentScope->FindVarSymbol(FromPtr(arg->Val->To<IdentifierAst>())); held != nullptr) {
        loan_utils::ReleaseLoans(loans, *held);
      }
    }

    // A field read off a temporary and passed by borrow ("f(&mk().a)", "mk().a.len()" with "&self") is not moved
    // out of it: the temporary stays whole, and is dropped whole as the statement ends.
    const auto receiver_self = is_receiver and target != nullptr ? target->FnParamGroup->GetSelfParam() : nullptr;
    if (arg->Conv != nullptr or (receiver_self != nullptr and receiver_self->Conv != nullptr)) {
      if (auto const *const postfix = arg->Val->To<PostfixExpressionAst>(); postfix != nullptr) {
        if (auto *const field = postfix->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>()) {
          meta.Facts->ReadByBorrow.Mark(*field);
        }
      }
    }

    // What a value made in the argument holds (a closure's captures, what a generator was given, "g(&mut x)") is lent
    // to a holder of its own, for the call to hold while it runs and then hand on. A variable is its own holder, and so
    // is the "let" a spread that is no place ("..g()") is read off, which is there once its first element is checked.
    const auto lowered = meta.Facts->Lowered.Find(*arg->Val);
    const auto makes_holder = lowered and not lowered->First.empty() and asts::IsRuntimeMemberAccess(*arg->Val);
    auto arg_ref = TypeRef();
    auto *sym = static_cast<analyse::scopes::VariableSymbol*>(nullptr);
    const auto read = [&] {
      arg_ref = arg->Val->InferTypeRef(sm, meta);
      sym = sm.CurrentScope->FindVarSymbolOutermost(*arg->Val).first;
    };
    if (not makes_holder) { read(); }
    auto value = Unique<memory_state::HeldValue>();
    if (not makes_holder and sym == nullptr and not arg_ref.IsBorrowed() and arg_ref.CanHoldBorrows()) {
      value = Unique<memory_state::HeldValue>(new memory_state::HeldValue(
        memory_state::HeldValue::Given(*sm.CurrentScope, arg->Val->InferType(sm, meta), *arg)));
    }

    {
      const auto _meta_guard = MetaGuard(meta);
      meta.Value = value.get();
      // What the arguments before it borrow stays borrowed while it is evaluated.
      const auto _in_call = call_loans.PutInBody();
      arg->CheckMemory(sm, meta);
    }
    if (makes_holder) { read(); }
    const auto arg_conv = arg->Conv != nullptr ? arg->Conv->Tag() : arg_ref.Conv;

    // A method taking "self" by value consumes its receiver, so it
    // cannot be reached through a borrow ("a.take()" with "a: &mut
    // A", or the "&mut" a chaining method hands back): the value
    // would be moved out while its owner still owns it, and freed
    // twice. The checks below miss it - moving a borrow variable is
    // fine, and a chained receiver is a temporary with no symbol.
    // Of a "Copy" type, the receiver is a copy of the value behind
    // the borrow ("x.add_wrapping(1)" with "x: &mut U64"): the
    // borrow is read, not passed on.
    const auto copies_through_borrow = arg->Conv == nullptr and receiver_self != nullptr
      and receiver_self->Conv == nullptr and arg_ref.IsBorrowed();
    if (copies_through_borrow and arg_ref.WithoutConvention().IsMoveOnly()) {
      common_errors::RaiseMovedOutOfBorrow(*arg->Val, FromPtr(sym));
    }

    // An argument that is itself a "&" borrow ("v[i]", a "&T" whatever "v" is) cannot be mutably borrowed, whatever
    // its root symbol: the borrow it is reached through says it is immutable here. A temporary has no symbol for the
    // checks below, so this reads the argument's own type.
    if (arg->Conv != nullptr and *arg->Conv == ConventionTag::MUT) {
      common_errors::RequireNotRefBorrow(arg_ref, *arg->Val, *arg->Conv);
    }

    // A borrowed argument with no symbol is held below as its own place ("a.items()" is "a" through the generator), so
    // a loan its value holds under that place is held by that borrow, made exclusive if the loan is: held apart, the
    // two overlap ("a.items().res()").
    const auto own_conv = sym != nullptr ? ConventionTag::MOV : arg_conv;
    const auto own_place = regions::PlaceAt(
      *arg->Val, own_conv != ConventionTag::MOV ? regions::PlaceOf(*arg->Val, *sm.CurrentScope, meta) : Nullopt);
    auto own_exclusive = own_conv == ConventionTag::MUT;
    if (value != nullptr and value->Holder != nullptr and call_loans.HoldMade(*arg, *value->Holder, own_place)) {
      own_exclusive = true;
    }

    // An argument with no outermost symbol ("v[mut i]", "&v.m()", a temporary) has none for the bookkeeping below to
    // key on. A borrow it makes, spelled or inferred, is still kept apart from the call's other borrows. A tuple or
    // array value checked its own elements.
    if (sym == nullptr) {
      if (arg_conv != ConventionTag::MOV) {
        // A borrowed temporary is held by nothing once the call is done, so its statement drops it. A field borrowed
        // off one ("&mk().a") is part of the temporary its read makes, which is dropped whole.
        // One that is kept is no temporary here ("_KeepTemporaries").
        if (drop_utils::FieldReadOffTemporary(*arg->Val, sm, meta) == nullptr
          and drop_utils::IsTemporary(*arg->Val, sm, meta)) { meta.Facts->BorrowedTemporaries.Mark(*arg); }
        const auto is_mut = arg_conv == ConventionTag::MUT or own_exclusive;
        const auto borrowed = regions::PlaceAtOf(*arg->Val, *sm.CurrentScope, meta);
        call_loans.Borrow(*arg, borrowed, is_mut);

        // Rooted at a holder ("v[mut i]", a place in its "GenOnce" frame), it is passed as a named holder is.
        if (auto *const root = borrowed.Of.has_value() ? borrowed.Of->Root : nullptr; root != nullptr) {
          call_loans.HoldNamed(*arg, *root, borrowed, arg_ref, true, is_mut);
          if (arg_conv == ConventionTag::MUT) { call_loans.MayFill(*arg, root, arg_ref); }
          call_loans.Pin(*arg, borrowed, is_mut);
        }
      }
      if (arg->Conv == nullptr) { mem_utils::MoveIntoBuild(*arg->Val, *arg, sm, meta); }
      continue;
    }

    // Ensure the argument isn't moved or partially moved (applies to all conventions: a borrow of a value with a part
    // missing hands the callee the hole). For non-symbolic arguments, nested checking is done via the argument itself
    // (tuples, arrays, etc). Can borrow attributes so don't check for moving from borrowed context right here.
    mem_utils::ValidateSymbolMemory(
      *arg->Val, *arg, sm, meta,
      {.CheckMove = false, .CheckMoveFromBorrowedCtx = false, .MarkMoves = false});

    // An argument rooted at a holder of loans (a borrow binding passed on, a closure or generator given or borrowed)
    // hands the callee the ways to what those loans borrow: the call holds them beside its other arguments' borrows,
    // so two ways to one place never reach a call together, whatever the holder's later uses. The holder is the root
    // of the place passed: a read off a "GenOnce" frame ("v[mut i]") is its frame's, not the name written ("v").
    const auto arg_at = regions::PlaceAtOf(*arg->Val, *sm.CurrentScope, meta);
    auto *const arg_root = arg_at.Of.has_value() and arg_at.Of->Root != nullptr ? arg_at.Of->Root : sym;
    call_loans.HoldNamed(
      *arg, *arg_root, arg_at, arg_ref, arg_ref.IsBorrowed() or arg_root->IsBorrow(), arg_conv != ConventionTag::REF);

    if (arg->Conv == nullptr) {
      // Ensure that attributes aren't being moved off of a borrowed value. Mark the move or partial move of the
      // argument. Function calls can only imply an inner scope, so it is guaranteed that lifetimes aren't being
      // extended.
      mem_utils::MoveIntoBuild(
        *arg->Val, *arg, sm, meta,
        {.CheckMoveFromBorrowedCtx = not copies_through_borrow, .MarkMoves = not copies_through_borrow,
          .Dest = call.has_value() ? mem_utils::MoveDest::kStaysInFrame : mem_utils::MoveDest::kEscapes});

      // A holder moved in hands its loans to the call, which hands them on.
      if (call.has_value() and arg->Val->To<IdentifierAst>() != nullptr and not sym->IsBorrow()
        and not arg_ref.IsCopy()) { call_loans.TakeFrom(*sym); }

      // Check the move doesn't overlap with any borrows. This is to ensure that "f(&x, x)" can never happen,
      // because the first argument requires the owned object to outlive the function call, and moving it as the
      // second argument breaks this. Doesn't apply to copyable types.
      if (not arg_ref.IsCopy()) { call_loans.CheckMove(*arg, arg_at); }

      // A borrow passed on as it is - a borrow parameter - is held
      // by a coroutine or future just as one written "&x" is.
      if (arg_ref.IsBorrowed()) { call_loans.Pin(*arg, arg_at, arg_ref.Conv == ConventionTag::MUT); }
      if (arg_ref.Conv == ConventionTag::MUT) { call_loans.MayFill(*arg, arg_root, arg_ref); }
    }

    else {
      // Immutable symbols, and immutable borrows even if their symbol is mutable, cannot be mutably borrowed. This
      // also catches "&mut self" method calls. An argument that is itself a "&" borrow, a symbol's or not, was rejected
      // above.
      const auto is_mut = *arg->Conv == ConventionTag::MUT;
      if (is_mut) { common_errors::RequireMutablyBorrowable(*sym, *arg->Conv, sm); }

      // An immutable borrow cannot overlap a mutable one; a mutable borrow cannot overlap any other borrow.
      // A receiver is borrowed as its "self" parameter takes it: "self.len()" through a "&mut self" only reads. A
      // forwarding call's receiver is projected, not written: the method called on what it yields decides.
      const auto writes = is_mut and (not is_receiver or (not meta.Facts->Forwarding.Has(*call) and receiver_self != nullptr
        and receiver_self->Conv != nullptr and receiver_self->Conv->Tag() == ConventionTag::MUT));
      if (writes) { call_loans.Write(*arg, arg_at, arg_root, arg_ref); }
      call_loans.Borrow(*arg, arg_at, is_mut);
      call_loans.Pin(*arg, arg_at, is_mut);
    }
  }
  call_loans.HandOn(call);
}

auto spp::asts::FunctionCallArgumentGroupAst::At(
  const char *key) const -> FunctionCallArgumentAst const* {
  // The keyword argument named "key".
  for (const auto *arg : GetKeywordArgs()) {
    if (arg->Name->Val == key) { return arg; }
  }
  return nullptr;
}

SPP_MOD_END
