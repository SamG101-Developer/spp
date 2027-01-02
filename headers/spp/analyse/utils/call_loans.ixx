module;
#include <spp/macros.hpp>

export module spp.analyse.utils.call_loans;
import spp.analyse.utils.loan_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.regions;
import spp.asts.meta.compiler_meta_data;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, enum class ConventionTag);
use(spp::asts, struct Ast);
use(spp::asts, struct ClosureExpressionAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct FunctionCallArgumentAst);
use(spp::asts, struct PostfixExpressionOperatorFunctionCallAst);

use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::call_loans {
  /// The borrows of one call, from its first argument to what is left holding
  /// them once it has run. While it runs it holds what its arguments borrow,
  /// each checked against the others and against the body's loans. Then what
  /// the arguments held goes to what can have kept it: the value the call
  /// makes, or something it was given by "&mut" ("v.append(c)").
  SPP_EXP_CLS class CallLoans {
  public:
    /// The body holds the call's loans so far, shared ("Loan::InCall"), while
    /// one argument's own parts are checked: a move or overwrite nested in it
    /// ("f(&x, g(x))") is refused against them.
    class InBody {
    public:
      InBody(memory_state::FlowState &body, loan_utils::LoanSet const &call, Ast const &owner);
      InBody(InBody const &) = delete;
      auto operator=(InBody const &) -> InBody& = delete;
      ~InBody();

    private:
      memory_state::FlowState &_Body;
      Ast const &_Owner;
    };

    /// The loans of "call" (its arguments). "pins" is whether it makes a
    /// coroutine or a future, which holds the borrows it is given.
    CallLoans(Ast const &call, bool pins, ScopeManager &sm, CompilerMetaData &meta);

    SPP_ATTR_NODISCARD auto PutInBody() const -> InBody;

    /// A value called through its function type is held by the call first: what
    /// it borrows, and, for a "FunRef" or "FunMut" held by a name, the borrow
    /// of it the call makes.
    auto HoldCallee(ExpressionAst &callee, ConventionTag conv) -> void;

    /// What a value made in "arg" holds ("holder"'s loans) is held by the call.
    /// One under "place", what "arg" itself borrows, is held by that borrow
    /// ("a.items().res()"): whether it has to be exclusive for it.
    SPP_ATTR_NODISCARD auto HoldMade(
      FunctionCallArgumentAst const &arg, VariableSymbol const &holder, regions::PlaceAt const &place) -> bool;

    /// "arg" gives the call "root", or a part of it ("at"): the call holds what
    /// "root" borrows, as exclusively as it is given it (a "&" of a holder of a
    /// "&mut" only reads through it), and may keep it if "type" can. Given a
    /// borrow ("is_borrow"), it is given what the values that reaches hold.
    auto HoldNamed(
      FunctionCallArgumentAst const &arg, VariableSymbol const &root, regions::PlaceAt const &at, TypeRef const &type,
      bool is_borrow, bool exclusive) -> void;

    /// "arg" borrows "place" for the call while it runs.
    auto Borrow(FunctionCallArgumentAst const &arg, regions::PlaceAt const &place, bool is_mut) -> void;

    /// A coroutine or future holds the borrow "arg" gives it past the call, so
    /// it may not be made into a "ret".
    auto Pin(FunctionCallArgumentAst const &arg, regions::PlaceAt const &place, bool is_mut) -> void;

    /// "arg" lets the call write to "root", of "type", so it can put what its
    /// other arguments hold in it, or in what it borrows mutably.
    auto MayFill(FunctionCallArgumentAst const &arg, VariableSymbol *root, TypeRef const &type) -> void;

    /// "MayFill" through a "&mut" of "place" written for the call, which may
    /// not replace what an enclosing call borrows ("RefuseReplacingCallLoans").
    auto Write(
      FunctionCallArgumentAst const &arg, regions::PlaceAt const &place, VariableSymbol *root,
      TypeRef const &type) -> void;

    /// "place" is moved into the call, which nothing may be borrowing.
    auto CheckMove(FunctionCallArgumentAst const &arg, regions::PlaceAt const &place) -> void;

    /// "holder" is moved into the call whole, and is left holding nothing.
    auto TakeFrom(VariableSymbol const &holder) -> void;

    /// The arguments are all given, to "call" (none for a group that is no
    /// call): hand what they held to what can have kept it, all of which that
    /// has to outlive.
    auto HandOn(Opt<PostfixExpressionOperatorFunctionCallAst&> call) -> void;

  private:
    /// Each kept with its argument: what is reached through an argument never
    /// holds the way it was reached ("g.send(x)" does not put "g" in what "g"
    /// borrows).
    template <typename T>
    using _ByArg = Vec<Pair<FunctionCallArgumentAst const*, T>>;

    auto _HoldCaptures(ClosureExpressionAst const &closure) -> void;
    auto _HoldLoansOf(
      VariableSymbol const &holder, Ast const &use, bool exclusive, Opt<regions::Place> const &through) -> void;

    Ast const &_Call;
    bool _Pins;
    ScopeManager &_Sm;
    CompilerMetaData &_Meta;

    /// The body's loans, and those the call holds while it runs.
    loan_utils::LoanSet &_Body;
    loan_utils::LoanSet _Held;

    /// What a coroutine or future holds from then on, once every argument is
    /// worked out.
    loan_utils::LoanSet _Lent;

    /// What the arguments held as values, what the call could put it in, and
    /// the names moved into it.
    _ByArg<loan_utils::Loan> _Given;
    _ByArg<VariableSymbol*> _Keepers;
    Vec<VariableSymbol const*> _Emptied;
  };
}
