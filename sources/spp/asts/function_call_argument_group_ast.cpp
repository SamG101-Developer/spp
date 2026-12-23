module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.function_call_argument_group_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.borrows;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.order_utils;
import spp.analyse.utils.regions;
import spp.analyse.utils.type_predicates;
import spp.asts.closure_expression_ast;
import spp.asts.closure_expression_capture_ast;
import spp.asts.closure_expression_capture_group_ast;
import spp.asts.closure_expression_parameter_and_capture_group_ast;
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
import spp.asts.token_ast;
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

namespace spp::asts {
  namespace {
    /// The call's loans so far put in the body, shared ("Loan::InCall"), while one argument's own parts are checked,
    /// and taken out again when this ends, a throw included. The argument itself is checked against the call's loans.
    struct CallLoansInBody {
      analyse::utils::memory_state::LoanSet &Body;
      Ast const &Owner;

      CallLoansInBody(
        analyse::utils::memory_state::LoanSet &body, analyse::utils::memory_state::LoanSet const &call,
        Ast const &owner) :
        Body(body), Owner(owner) {
        for (auto loan : call) {
          loan.IsMut = false;
          loan.InCall = &owner;
          Body.emplace_back(std::move(loan));
        }
      }

      CallLoansInBody(CallLoansInBody const &) = delete;
      auto operator=(CallLoansInBody const &) -> CallLoansInBody& = delete;
      ~CallLoansInBody() { analyse::utils::memory_state::ReleaseCallLoans(Body, Owner); }
    };
  }

  /// Whether "closure" carries borrows out of the call: a capture written as a borrow, or one moving in a holder of
  /// loans ("$0" an "async" call binds "v[0]" to), whose loans the closure's holder then takes.
  static auto CarriesBorrows(
    ClosureExpressionAst const &closure, analyse::utils::memory_state::LoanSet const &loans, ScopeManager const &sm)
    -> bool;

  /// The borrows a value with no name holds while it lives: a coroutine's or "async" call's borrowed arguments, and
  /// what a value with no name given to it by value holds ("id(g(&mut x))"). None if its type holds no borrows.
  static auto PinnedBy(
    ExpressionAst &val, ScopeManager &sm, CompilerMetaData &meta)
    -> analyse::utils::memory_state::LoanSet;

  /// A closure's borrowed captures are held by the call while it runs, as its arguments' borrows are.
  static auto HoldCaptures(
    ClosureExpressionAst const &closure, analyse::utils::memory_state::LoanSet &call_loans, ScopeManager const &sm)
    -> void;

  /// What "holder" (a closure, a generator, a "GenOnce" frame, a borrow binding) borrows is held by the call while
  /// it runs, as exclusively as the call is given it: a "&" of a holder of a "&mut" only reads through it.
  static auto HoldLoansOf(
    analyse::scopes::VariableSymbol const &holder, Ast const &use, analyse::utils::memory_state::LoanSet const &loans,
    analyse::utils::memory_state::LoanSet &call_loans, bool exclusive = true,
    Opt<analyse::utils::regions::Place> const &through = Nullopt)
    -> void;

  /// A value called through its function type is held by the call first: what it borrows, and, for a "FunRef" or
  /// "FunMut" held by a name, the borrow of it the call makes.
  static auto HoldCallee(
    ExpressionAst &callee, ConventionTag conv, analyse::utils::memory_state::LoanSet &loans,
    analyse::utils::memory_state::LoanSet &call_loans, ScopeManager &sm, CompilerMetaData &meta)
    -> void;
}

auto spp::asts::PinnedBy(
  ExpressionAst &val, ScopeManager &sm, CompilerMetaData &meta)
  -> analyse::utils::memory_state::LoanSet {
  using namespace analyse::utils;
  auto held = memory_state::LoanSet();
  // "async f(..)" holds what the call it was written as is given by borrow (that call is analysed only as lowered).
  auto const *const unary = val.To<UnaryExpressionAst>();
  const auto is_async = unary != nullptr and unary->Op->To<UnaryExpressionOperatorAsyncAst>() != nullptr;
  auto &made = is_async ? *unary->Expr : val;
  auto const *const postfix = made.To<PostfixExpressionAst>();
  auto const *const call = postfix != nullptr ? postfix->Op->To<PostfixExpressionOperatorFunctionCallAst>() : nullptr;
  if (call == nullptr) { return held; }
  const auto pins = is_async or call->MakesHolder();
  for (auto const &arg : call->FnArgGroup->Args) {
    if (arg->Conv == nullptr and not is_async) { held.append_range(PinnedBy(*arg->Val, sm, meta)); }
    if (arg->Conv == nullptr or not pins) { continue; }
    const auto place = regions::PlaceAtOf(*arg->Val, *sm.CurrentScope);
    held.push_back({.Borrowed = place, .IsMut = *arg->Conv == ConventionTag::MUT});
  }
  if (held.empty()) { return held; }
  const auto ref = val.InferTypeRef(sm, meta);
  if (ref.Symbol == nullptr or not ref.Symbol->CanHoldBorrows()) { held.clear(); }
  return held;
}

auto spp::asts::CarriesBorrows(
  ClosureExpressionAst const &closure, analyse::utils::memory_state::LoanSet const &loans, ScopeManager const &sm)
  -> bool {
  using namespace analyse::utils;
  if (closure.HasBorrowedCaptures()) { return true; }
  for (auto const &cap : closure.PcGroup->CaptureGroup->Captures) {
    auto const *const sym = sm.CurrentScope->FindVarSymbol(FromPtr(cap->Val->To<IdentifierAst>()));
    if (sym != nullptr and not memory_state::LoansHeldBy(loans, *sym).empty()) { return true; }
  }
  return false;
}

auto spp::asts::HoldCaptures(
  ClosureExpressionAst const &closure, analyse::utils::memory_state::LoanSet &call_loans, ScopeManager const &sm)
  -> void {
  using namespace analyse::utils;
  for (auto const &cap : closure.PcGroup->CaptureGroup->Captures) {
    if (cap->Conv == nullptr) { continue; }
    borrows::HoldCallBorrow(
      regions::PlaceAtOf(*cap->Val, *sm.CurrentScope), *cap->Conv == ConventionTag::MUT, call_loans, *cap->Val);
  }
}

auto spp::asts::HoldLoansOf(
  analyse::scopes::VariableSymbol const &holder, Ast const &use, analyse::utils::memory_state::LoanSet const &loans,
  analyse::utils::memory_state::LoanSet &call_loans, const bool exclusive,
  Opt<analyse::utils::regions::Place> const &through)
  -> void {
  using namespace analyse::utils;
  for (auto const *held : memory_state::LoansHeldBy(loans, holder)) {
    borrows::HoldCallBorrow(regions::Reached(held->Borrowed, through), held->IsMut and exclusive, call_loans, use);
  }
}

auto spp::asts::HoldCallee(
  ExpressionAst &callee, const ConventionTag conv, analyse::utils::memory_state::LoanSet &loans,
  analyse::utils::memory_state::LoanSet &call_loans, ScopeManager &sm, CompilerMetaData &meta)
  -> void {
  using namespace analyse::utils;

  // A closure written where it is called holds its captures; nothing else holds it.
  if (auto const *const closure = Unparenthesised(callee)->To<ClosureExpressionAst>(); closure != nullptr) {
    HoldCaptures(*closure, call_loans, sm);
    return;
  }

  // A "FunMut" is called through a mutable borrow of it, which a "&" borrow ("(v[i])()") does not give.
  const auto is_mut = conv == ConventionTag::MUT;
  if (is_mut) { common_errors::RequireNotRefBorrow(callee.InferTypeRef(sm, meta), callee, callee); }

  // A temporary ("mk()()") is the call's alone; a named one holds what it borrows, and is borrowed itself.
  const auto [sym, _] = sm.CurrentScope->FindVarSymbolOutermost(*Unparenthesised(callee)->To<ExpressionAst>());
  if (sym == nullptr) { return; }
  HoldLoansOf(*sym, callee, loans, call_loans);
  if (conv == ConventionTag::MOV) { return; }
  if (is_mut) { common_errors::RequireMutablyBorrowable(*sym, callee, sm); }
  borrows::HoldBorrow(regions::PlaceAtOf(callee, *sm.CurrentScope), is_mut, loans, call_loans, callee, sm);
}

SPP_MOD_BEGIN
auto spp::asts::FunctionCallArgumentGroupAst::NewEmpty() -> Unique<FunctionCallArgumentGroupAst> {
  // Empty ast.
  return MakeUnique<FunctionCallArgumentGroupAst>(
    nullptr, decltype(Args)(), nullptr);
}

spp::asts::FunctionCallArgumentGroupAst::FunctionCallArgumentGroupAst(
  decltype(TokL) &&tok_l,
  decltype(Args) &&args,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Args(std::move(args)),
  TokR(std::move(tok_r)) {
}

spp::asts::FunctionCallArgumentGroupAst::~FunctionCallArgumentGroupAst() = default;

auto spp::asts::FunctionCallArgumentGroupAst::PosStart() const -> std::size_t {
  // Use the "(" token.
  return TokL != nullptr ? TokL->PosStart() : Args.empty() ? 0 : Args.front()->PosStart();
}

auto spp::asts::FunctionCallArgumentGroupAst::PosEnd() const -> std::size_t {
  // Use the ")" token.
  return TokR != nullptr ? TokR->PosEnd() : Args.empty() ? 0 : Args.back()->PosEnd();
}

auto spp::asts::FunctionCallArgumentGroupAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<FunctionCallArgumentGroupAst>(
    AstClone(TokL),
    AstCloneVec(Args),
    AstClone(TokR));
  ast->SpreadTemps = AstCloneVec(SpreadTemps);
  return ast;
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

auto spp::asts::FunctionCallArgumentGroupAst::Stage7_AnalyseSemantics(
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
  expanded_args.reserve(Args.size());
  for (auto &arg : Args) {
    const auto pos_arg = arg->To<FunctionCallArgumentPositionalAst>();
    auto spread = pos_arg != nullptr and pos_arg->TokUnpack != nullptr
      ? expr_utils::ExpandTupleSpread(*arg->Val, *pos_arg->TokUnpack, sm, meta)
      : Nullopt;
    if (not spread.has_value()) {
      expanded_args.emplace_back(std::move(arg));
      continue;
    }
    if (spread->Temp != nullptr) { SpreadTemps.emplace_back(std::move(spread->Temp)); }
    for (auto &elem : spread->Elems) {
      expanded_args.emplace_back(MakeUnique<FunctionCallArgumentPositionalAst>(
        AstClone(arg->Conv), nullptr, std::move(elem)));
    }
  }
  Args = std::move(expanded_args);

  // Analyse the arguments. The immutability/borrow mutation
  // checks are deferred to Stage8, because the "self" argument's
  // convention (for method calls) is only applied after overload
  // resolution.
  for (auto const &[i, arg] : Args | genex::views::enumerate) {
    const auto _meta_guard = MetaGuard(meta);
    SPP_RETURN_TYPE_OVERLOAD_HELPER(arg->Val.get()) {
      meta.ReturnTypeOverloadResolverType = i < ExpectedTypes.size() ? ExpectedTypes[i] : nullptr;
    }
    arg->Stage7_AnalyseSemantics(sm, meta);
  }
}

auto spp::asts::FunctionCallArgumentGroupAst::GenerateSpreadTemps(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) const -> void {
  for (auto const &temp : SpreadTemps) { temp->Stage11_CodeGen(sm, meta, ctx); }
}

auto spp::asts::FunctionCallArgumentGroupAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  CheckMemoryFor(Nullopt, sm, meta);
}

auto spp::asts::FunctionCallArgumentGroupAst::CheckMemoryFor(
  Opt<PostfixExpressionOperatorFunctionCallAst&> call, ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // The temporaries spread arguments are read off are made first.
  for (auto const &temp : SpreadTemps) { temp->Stage8_CheckMemory(sm, meta); }

  // If the target is a coroutine, or the target is called
  // as "async", then pins are required.
  auto target = call.has_value() ? call->ResolvedProto() : nullptr;
  const auto is_target_coro = target != nullptr and target->IsCoroutine();
  const auto pins_required = (call.has_value() and call->IsAsync()) or is_target_coro;

  // The law of exclusivity: the borrows the arguments make are held by the call while it runs ("call_loans"), and
  // are checked against each other and against every loan already held in the body.
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  auto call_loans = memory_state::LoanSet();
  if (const auto callee = call.has_value() ? call->IndirectCallee() : Nullopt; callee.has_value()) {
    HoldCallee(*callee->first, callee->second, loans, call_loans, sm, meta);
  }

  // Get potential handle to bind escaping borrows to.
  const auto handle = meta.AssignmentTarget;
  const auto handle_sym = mem_utils::AssignmentTargetSymbol(*sm.CurrentScope, meta);
  const auto handle_pending = mem_utils::IsBeingDeclared(FromPtr(handle_sym), meta);

  // A coroutine or future created straight into a "ret" leaves
  // the function with every borrow it was given, and nothing
  // outside the function knows it holds them.
  // Whether the value the call makes can hold what its arguments give it, for that value's holder to hold.
  const auto carries = [&] {
    const auto result = call.has_value() and handle_sym != nullptr ? call->InferTypeRef(sm, meta) : TypeRef();
    return result.Symbol != nullptr and not result.IsBorrowed() and result.Symbol->CanHoldBorrows();
  };
  const auto into_return = mem_utils::IntoReturn(meta);
  const auto raise_if_returned = [&](FunctionCallArgumentAst const &arg) {
    if (not into_return or not pins_required) { return; }
    const auto arg_type = arg.Val->InferType(sm, meta);
    Raise<SppSecondClassBorrowViolationError>(ERR_ARGS(*arg.Val, *arg_type, "returned coroutine argument"));
  };

  for (auto const &arg : Args) {
    const auto is_receiver = call.has_value() and call->IsReceiverArg(*arg);

    // A drop ends the value it is given, and with it every loan the value holds ("drop_utils::EndsArgument"). They end
    // before the argument is read: dropping frees a frame or an environment without using what it borrowed, so a
    // conflict recorded on one of those loans is not a use, and the holder, holding nothing, can be moved into it.
    if (target != nullptr and arg->Val->To<IdentifierAst>() != nullptr
      and drop_utils::EndsArgument(*target, *arg, is_receiver, sm, meta)) {
      if (auto *const held = sm.CurrentScope->FindVarSymbol(FromPtr(arg->Val->To<IdentifierAst>())); held != nullptr) {
        memory_state::ReleaseLoans(loans, *held);
      }
    }

    const auto closure_arg = arg->Val->To<ClosureExpressionAst>();
    const auto arg_carries_borrows = closure_arg != nullptr and CarriesBorrows(*closure_arg, loans, sm);

    // A field read off a temporary and passed by borrow ("f(&mk().a)", "mk().a.len()" with "&self") is not moved
    // out of it: the temporary stays whole, and is dropped whole as the statement ends.
    const auto receiver_self = is_receiver and target != nullptr ? target->FnParamGroup->GetSelfParam() : nullptr;
    if (arg->Conv != nullptr or (receiver_self != nullptr and receiver_self->Conv != nullptr)) {
      if (auto const *const postfix = arg->Val->To<PostfixExpressionAst>(); postfix != nullptr) {
        if (auto *const field = postfix->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>()) {
          field->ReadByBorrow = true;
        }
      }
    }

    {
      const auto _meta_guard = MetaGuard(meta);
      if ((arg->Conv == nullptr or not pins_required) and not arg_carries_borrows) {
        meta.AssignmentTarget = nullptr;
      }
      // What the arguments before it borrow stays borrowed while it is evaluated: a move or overwrite nested in it
      // ("f(&x, g(x))") is refused against them.
      const auto _in_call = CallLoansInBody(loans, call_loans, *this);
      arg->Stage8_CheckMemory(sm, meta);
    }

    // A closure written as an argument holds its borrowed captures while the call runs, as the call holds its other
    // arguments' borrows: a captured "&mut x" beside an argument "&mut x" is two ways to one place. Checked against
    // the call's own borrows only: the captures were checked against the body's loans as they were captured.
    if (closure_arg != nullptr) { HoldCaptures(*closure_arg, call_loans, sm); }

    auto [sym, _] = sm.CurrentScope->FindVarSymbolOutermost(*arg->Val);
    const auto arg_ref = arg->Val->InferTypeRef(sm, meta);

    // A coroutine or future holds a borrow it is given past the call (the call holds it while it runs).
    const auto pin = [&](regions::PlaceAt const &place, const bool is_mut) {
      raise_if_returned(*arg);
      if (handle_sym != nullptr and pins_required) {
        memory_state::Lend(loans, memory_state::Loan{.Borrowed = place, .IsMut = is_mut, .Holder = handle_sym, .Pending = handle_pending});
      }
    };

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

    // What a generator or future with no name in the argument holds ("g(&mut x)", "v.iter_mut()") is held by the
    // call, and, given by value to a call making a value that can hold it, by that value's holder ("let c =
    // id(g(&mut x))"). A borrowed argument with no symbol is held below as its own place ("a.items()" is "a" through
    // the generator), so a pin under that place is held by that borrow, made exclusive if the pin is: held apart, the
    // two overlap ("a.items().res()").
    const auto own_conv = sym != nullptr
      ? ConventionTag::MOV
      : arg->Conv != nullptr ? arg->Conv->Tag() : arg_ref.Conv;
    const auto own_place = own_conv != ConventionTag::MOV ? regions::PlaceOf(*arg->Val, *sm.CurrentScope) : Nullopt;
    auto own_exclusive = own_conv == ConventionTag::MUT;
    for (auto loan : PinnedBy(*arg->Val, sm, meta)) {
      const auto under_own = own_place.has_value() and loan.Borrowed.Of.has_value()
        and regions::Relate(*own_place, *loan.Borrowed.Of) != regions::MemRegionRelation::Disjoint;
      if (under_own) { own_exclusive = own_exclusive or loan.IsMut; }
      else { borrows::HoldCallBorrow(loan.Borrowed, loan.IsMut, call_loans, *arg->Val); }
      if (arg->Conv != nullptr or not carries()) { continue; }
      loan.Holder = handle_sym;
      loan.Pending = handle_pending;
      loans.emplace_back(std::move(loan));
    }

    // An argument with no outermost symbol ("v[mut i]", "&v.m()", a temporary) has none for the bookkeeping below to
    // key on. A borrow it makes, spelled or inferred, is still kept apart from the call's other borrows. A tuple or
    // array value has its elements checked.
    if (sym == nullptr) {
      if (const auto conv = arg->Conv != nullptr ? arg->Conv->Tag() : arg_ref.Conv; conv != ConventionTag::MOV) {
        // A borrowed temporary is held by nothing once the call is done, so its statement drops it. A field borrowed
        // off one ("&mk().a") is part of the temporary its read makes, which is dropped whole.
        arg->DropsTemporary = drop_utils::FieldReadOffTemporary(*arg->Val, sm, meta) == nullptr
          and drop_utils::IsTemporary(*arg->Val, sm, meta);
        const auto is_mut = conv == ConventionTag::MUT or own_exclusive;
        const auto borrowed = regions::PlaceAtOf(*arg->Val, *sm.CurrentScope);
        borrows::HoldBorrow(borrowed, is_mut, loans, call_loans, *arg->Val, sm);

        // Rooted at a holder ("v[mut i]", a place in its "GenOnce" frame), it is passed as a named holder is.
        if (auto const *const root = borrowed.Of.has_value() ? borrowed.Of->Root : nullptr; root != nullptr) {
          HoldLoansOf(*root, *arg->Val, loans, call_loans, is_mut, borrowed.Of);
          pin(borrowed, is_mut);
        }
      }
      if (arg->Conv == nullptr) { mem_utils::ValidateSymbolMemory(*arg->Val, *arg, sm, meta); }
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
    const auto arg_place = regions::PlaceOf(*arg->Val, *sm.CurrentScope);
    auto const *const arg_root = arg_place.has_value() and arg_place->Root != nullptr ? arg_place->Root : sym;
    const auto arg_conv = arg->Conv != nullptr ? arg->Conv->Tag() : arg_ref.Conv;
    HoldLoansOf(*arg_root, *arg->Val, loans, call_loans, arg_conv != ConventionTag::REF, arg_place);

    if (arg->Conv == nullptr) {
      // Ensure that attributes aren't being moved off of a borrowed value. Mark the move or partial move of the
      // argument. Function calls can only imply an inner scope, so it is guaranteed that lifetimes aren't being
      // extended.
      if (copies_through_borrow) {
        mem_utils::ValidateSymbolMemory(*arg->Val, *arg, sm, meta, {.CheckMoveFromBorrowedCtx = false, .MarkMoves = false});
      }
      else {
        mem_utils::ValidateSymbolMemory(*arg->Val, *arg, sm, meta);
      }

      // A borrow passed on as it is - a borrow parameter - is held
      // by a coroutine or future just as one written "&x" is.
      if (arg_ref.IsBorrowed()) {
        pin(regions::PlaceAtOf(*arg->Val, *sm.CurrentScope), arg_ref.Conv == ConventionTag::MUT);
      }

      // Check the move doesn't overlap with any borrows. This is to ensure that "f(&x, x)" can never happen,
      // because the first argument requires the owned object to outlive the function call, and moving it as the
      // second argument breaks this. Doesn't apply to copyable types.
      if (not arg_ref.IsCopy()) {
        borrows::CheckAgainstLoans(
          regions::PlaceAtOf(*arg->Val, *sm.CurrentScope), true, loans, call_loans, *arg->Val, sm);
      }
    }

    else {
      // Immutable symbols, and immutable borrows even if their symbol is mutable, cannot be mutably borrowed. This
      // also catches "&mut self" method calls. An argument that is itself a "&" borrow, a symbol's or not, was rejected
      // above.
      const auto is_mut = *arg->Conv == ConventionTag::MUT;
      if (is_mut) { common_errors::RequireMutablyBorrowable(*sym, *arg->Conv, sm); }

      // An immutable borrow cannot overlap a mutable one; a mutable borrow cannot overlap any other borrow.
      const auto borrowed = regions::PlaceAtOf(*arg->Val, *sm.CurrentScope);
      // A receiver is borrowed as its "self" parameter takes it: "self.len()" through a "&mut self" only reads. A
      // forwarding call's receiver is projected, not written: the method called on what it yields decides.
      const auto writes = is_mut and (not is_receiver or (not call->IsForwarding and receiver_self != nullptr
        and receiver_self->Conv != nullptr and receiver_self->Conv->Tag() == ConventionTag::MUT));
      if (writes) { borrows::RefuseReplacingCallLoans(borrowed, loans, *arg->Val); }
      borrows::HoldBorrow(borrowed, is_mut, loans, call_loans, *arg->Val, sm);
      pin(borrowed, is_mut);
    }
  }
}

auto spp::asts::FunctionCallArgumentGroupAst::At(
  const char *key) const -> FunctionCallArgumentAst const* {
  // The keyword argument named "key".
  for (const auto *arg : GetKeywordArgs()) {
    if (arg->Name->Val == key) { return arg; }
  }
  return nullptr;
}

auto spp::asts::FunctionCallArgumentGroupAst::IsAllowedInDefault() const -> bool {
  // One bad argument prevents the entire group from being
  // allowed in this specific context.
  return genex::all_of(Args, [](auto const &x) { return x->IsAllowedInDefault(); });
}

SPP_MOD_END
