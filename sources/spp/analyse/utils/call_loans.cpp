module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.call_loans;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.borrows;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.marker_sups;
import spp.asts.ast;
import spp.asts.closure_expression_ast;
import spp.asts.closure_expression_capture_ast;
import spp.asts.closure_expression_capture_group_ast;
import spp.asts.closure_expression_parameter_and_capture_group_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_prototype_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.type_ast;
import spp.asts.utils.ast_utils;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ClosureExpressionAst);
use_alias(spp::asts, ConventionTag);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FunctionCallArgumentAst);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, PostfixExpressionOperatorFunctionCallAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::call_loans {
  /// What the value "holder" is holds: of a borrow ("r" of a "&Vec[..]", a "GenOnce" frame's "v[0]"), what the values
  /// it reaches hold, and not the borrows and frames it reaches them by.
  static auto LoansOfValue(
    VariableSymbol const &holder, bool is_borrow, loan_utils::LoanSet const &loans) -> loan_utils::LoanSet;

  /// What is written through a "&mut" of "root": itself, and whatever it borrows mutably ("r" of a "&mut v").
  static auto WrittenThrough(
    VariableSymbol &root, loan_utils::LoanSet const &loans) -> Vec<VariableSymbol*>;

  /// Whether "target" asks for a "ThreadSafe" type ("spawn[F: .. and ThreadSafe]", or its block does): what it is given
  /// may go to a thread, which can outlive this function.
  static auto MayReachAThread(FunctionPrototypeAst const &target) -> bool;
}

auto spp::analyse::utils::call_loans::LoansOfValue(
  VariableSymbol const &holder, const bool is_borrow, loan_utils::LoanSet const &loans) -> loan_utils::LoanSet {
  auto out = loan_utils::LoanSet();
  const auto is_way = [](VariableSymbol const &sym) {
    auto const &scope = *sym.ScopeDefinedIn;
    return sym.IsBorrow() or marker_sups::GenSupOf(sym.TypeRefIn(scope), scope).Symbol != nullptr;
  };
  for (auto const *loan : loan_utils::LoansHeldBy(loans, holder)) {
    if (not is_borrow) { out.push_back(*loan); }
    else if (auto const *const reached = loan_utils::RootOf(*loan); reached != nullptr and reached != &holder
      and not is_way(*reached)) {
      for (auto const *held : loan_utils::LoansHeldBy(loans, *reached)) { out.push_back(*held); }
    }
  }
  return out;
}

auto spp::analyse::utils::call_loans::WrittenThrough(
  VariableSymbol &root, loan_utils::LoanSet const &loans) -> Vec<VariableSymbol*> {
  auto out = Vec<VariableSymbol*>{&root};
  for (auto i = 0uz; i < out.size(); ++i) {
    for (auto const *loan : loan_utils::LoansHeldBy(loans, *out[i])) {
      auto *const reached = loan_utils::RootOf(*loan);
      if (loan->IsMut and reached != nullptr and not genex::contains(out, reached)) { out.emplace_back(reached); }
    }
  }
  return out;
}

auto spp::analyse::utils::call_loans::MayReachAThread(
  FunctionPrototypeAst const &target) -> bool {
  for (auto const *s = target.Template()->GetAstScope(); s != nullptr; s = s->Parent) {
    if (genex::any_of(s->GetAllTypeSymbols(true), [](auto const *sym) {
      return sym->Kind == scopes::TypeKind::GnTypeParam and sym->IsThreadSafe();
    })) { return true; }
  }
  return false;
}

SPP_MOD_BEGIN
spp::analyse::utils::call_loans::CallLoans::InBody::InBody(
  memory_state::FlowState &body, loan_utils::LoanSet const &call, Ast const &owner) :
  _Body(body),
  _Owner(owner) {
  _Body.Calls.emplace_back(&owner);
  for (auto loan : call) {
    loan.IsMut = false;
    loan.InCall = &owner;
    _Body.Loans.emplace_back(std::move(loan));
  }
}

spp::analyse::utils::call_loans::CallLoans::InBody::~InBody() {
  _Body.Calls.pop_back();
  loan_utils::ReleaseCallLoans(_Body.Loans, _Owner);
}

spp::analyse::utils::call_loans::CallLoans::CallLoans(
  Ast const &call, const bool pins, ScopeManager &sm, CompilerMetaData &meta) :
  _Call(call),
  _Pins(pins),
  _Sm(sm),
  _Meta(meta),
  _Body(memory_state::LoansOf(*sm.CurrentScope)) {
}

auto spp::analyse::utils::call_loans::CallLoans::PutInBody() const -> InBody {
  return InBody(*memory_state::FlowOf(*_Sm.CurrentScope), _Held, _Call);
}

auto spp::analyse::utils::call_loans::CallLoans::HoldCallee(
  ExpressionAst &callee, const ConventionTag conv) -> void {
  // A closure written where it is called holds its captures; nothing else holds it.
  if (auto const *const closure = asts::Unparenthesised(callee)->To<ClosureExpressionAst>(); closure != nullptr) {
    _HoldCaptures(*closure);
    return;
  }

  // A "FunMut" is called through a mutable borrow of it, which a "&" borrow ("(v[i])()") does not give.
  const auto is_mut = conv == ConventionTag::MUT;
  if (is_mut) { common_errors::RequireNotRefBorrow(callee.InferTypeRef(_Sm, _Meta), callee, callee); }

  // A temporary ("mk()()") is the call's alone; a named one holds what it borrows, and is borrowed itself.
  const auto [sym, _] = _Sm.CurrentScope->FindVarSymbolOutermost(*asts::Unparenthesised(callee)->To<ExpressionAst>());
  if (sym == nullptr) { return; }
  _HoldLoansOf(*sym, callee, true, Nullopt);
  if (conv == ConventionTag::MOV) { return; }
  if (is_mut) { common_errors::RequireMutablyBorrowable(*sym, callee, _Sm); }
  borrows::HoldBorrow(regions::PlaceAtOf(callee, *_Sm.CurrentScope, _Meta), is_mut, _Body, _Held, callee, _Sm);
}

auto spp::analyse::utils::call_loans::CallLoans::HoldMade(
  FunctionCallArgumentAst const &arg, VariableSymbol const &holder, regions::PlaceAt const &place) -> bool {
  auto exclusive = false;
  for (auto const &loan : LoansOfValue(holder, false, _Body)) {
    if (regions::Overlap(place, loan.Borrowed)) { exclusive = exclusive or loan.IsMut; }
    else { borrows::HoldCallBorrow(loan.Borrowed, loan.IsMut, _Held, *arg.Val); }
    if (arg.Conv == nullptr) { _Given.emplace_back(&arg, loan); }
  }
  return exclusive;
}

auto spp::analyse::utils::call_loans::CallLoans::HoldNamed(
  FunctionCallArgumentAst const &arg, VariableSymbol const &root, regions::PlaceAt const &at, TypeRef const &type,
  const bool is_borrow, const bool exclusive) -> void {
  _HoldLoansOf(root, *arg.Val, exclusive, at.Of);
  if (not type.CanHoldBorrows()) { return; }
  for (auto const &loan : LoansOfValue(root, is_borrow, _Body)) { _Given.emplace_back(&arg, loan); }
}

auto spp::analyse::utils::call_loans::CallLoans::Borrow(
  FunctionCallArgumentAst const &arg, regions::PlaceAt const &place, const bool is_mut) -> void {
  borrows::HoldBorrow(place, is_mut, _Body, _Held, *arg.Val, _Sm);
}

auto spp::analyse::utils::call_loans::CallLoans::Pin(
  FunctionCallArgumentAst const &arg, regions::PlaceAt const &place, const bool is_mut) -> void {
  if (not _Pins or _Meta.Value == nullptr) { return; }

  // One created straight into a "ret" leaves the function with every borrow it was given, and nothing outside the
  // function knows it holds them.
  if (_Meta.Value->Leaves) {
    const auto type = arg.Val->InferType(_Sm, _Meta);
    Raise<errors::SppSecondClassBorrowViolationError>(ERR_ARGS(*arg.Val, *type, "returned coroutine argument"));
  }
  if (_Meta.Value->Holder == nullptr) { return; }
  _Lent.push_back({.Borrowed = place, .IsMut = is_mut, .Holder = _Meta.Value->Holder});
}

auto spp::analyse::utils::call_loans::CallLoans::MayFill(
  FunctionCallArgumentAst const &arg, VariableSymbol *const root, TypeRef const &type) -> void {
  if (root == nullptr or not type.CanHoldBorrows()) { return; }
  for (auto *const keeper : WrittenThrough(*root, _Body)) { _Keepers.emplace_back(&arg, keeper); }
}

auto spp::analyse::utils::call_loans::CallLoans::Write(
  FunctionCallArgumentAst const &arg, regions::PlaceAt const &place, VariableSymbol *const root,
  TypeRef const &type) -> void {
  borrows::RefuseReplacingCallLoans(place, _Body, *arg.Val);
  MayFill(arg, root, type);
}

auto spp::analyse::utils::call_loans::CallLoans::CheckMove(
  FunctionCallArgumentAst const &arg, regions::PlaceAt const &place) -> void {
  borrows::CheckAgainstLoans(place, true, _Body, _Held, *arg.Val, _Sm);
}

auto spp::analyse::utils::call_loans::CallLoans::TakeFrom(
  VariableSymbol const &holder) -> void {
  borrows::RaiseIfConflictedUse(holder, *_Sm.CurrentScope);
  _Emptied.emplace_back(&holder);
}

auto spp::analyse::utils::call_loans::CallLoans::HandOn(
  Opt<PostfixExpressionOperatorFunctionCallAst&> call) -> void {
  for (auto &loan : _Lent) { loan_utils::Lend(_Body, std::move(loan)); }
  for (auto const *holder : _Emptied) { loan_utils::ReleaseLoans(_Body, *holder); }
  if (_Given.empty()) { return; }

  // A function type does not say what its value captured, so "ThreadSafe" lets one holding a borrow through.
  if (auto const *const target = call.has_value() ? call->ResolvedProto(_Meta) : nullptr;
    target != nullptr and MayReachAThread(*target)) {
    const auto crosses = genex::find_if(_Given, [](auto const &x) { return x.first->Conv == nullptr; });
    RaiseIf<errors::SppMovingEscapingBorrowedMemoryError>(
      crosses != _Given.end(), ERR_ARGS(crosses->second.Borrowed.Site, *crosses->first));
  }

  // What is kept has to outlive what keeps it: the function, if that is returned.
  const auto made = call.has_value() and _Meta.Value != nullptr ? call->InferTypeRef(_Sm, _Meta) : TypeRef();
  if (not made.IsBorrowed() and made.CanHoldBorrows()) {
    const auto leaves = genex::find_if(_Given, [](auto const &x) { return not x.second.Yielded; });
    RaiseIf<errors::SppMovingEscapingBorrowedMemoryError>(
      _Meta.Value->Leaves and leaves != _Given.end(), ERR_ARGS(leaves->second.Borrowed.Site, _Meta.Value->Into));
    if (auto *const holder = _Meta.Value->Holder; holder != nullptr) {
      for (auto const &[_, loan] : _Given) { loan_utils::KeepLoan(_Body, loan, *holder); }
    }
  }
  for (auto const &[by, keeper] : _Keepers) {
    for (auto const &[arg, loan] : _Given) {
      if (arg != by) { loan_utils::KeepLoan(_Body, loan, *keeper, true); }
    }
    borrows::EnforceBorrowsOutliveHolder(*keeper, Nullopt, _Call, _Sm);
  }
}

auto spp::analyse::utils::call_loans::CallLoans::_HoldCaptures(
  ClosureExpressionAst const &closure) -> void {
  for (auto const &cap : closure.PcGroup->CaptureGroup->Captures) {
    if (cap->Conv == nullptr) { continue; }
    borrows::HoldCallBorrow(
      regions::PlaceAtOf(*cap->Val, *_Sm.CurrentScope, _Meta), *cap->Conv == ConventionTag::MUT, _Held, *cap->Val);
  }
}

auto spp::analyse::utils::call_loans::CallLoans::_HoldLoansOf(
  VariableSymbol const &holder, Ast const &use, const bool exclusive, Opt<regions::Place> const &through) -> void {
  for (auto const *held : loan_utils::LoansHeldBy(_Body, holder)) {
    borrows::HoldCallBorrow(regions::Reached(held->Borrowed, through), held->IsMut and exclusive, _Held, use);
  }
}

SPP_MOD_END
