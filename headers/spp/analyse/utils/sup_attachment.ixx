module;
#include <spp/macros.hpp>

export module spp.analyse.utils.sup_attachment;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct ScopeTree);
use(spp::analyse::utils::sup_attachment, struct BlockMatch);
use(spp::analyse::utils::sup_attachment, struct HalfRead);
use(spp::analyse::utils::sup_attachment, struct Matching);
use(spp::asts, struct IdentifierAst);
use(spp::asts::meta, struct CompilerMetaData);

/// A read of "Of"'s super scopes while they were still being matched, and which
/// they were ("Scope::SupsVersion").
SPP_EXP_CLS struct spp::analyse::utils::sup_attachment::HalfRead {
  scopes::Scope const *Of;
  std::uint64_t Version;
};

/// A "sup" block matched against the type "Over", with its instance and that
/// one's super class once they are made. Refused, it is matched again if what
/// it read half matched ("Read") has changed since.
SPP_EXP_CLS struct spp::analyse::utils::sup_attachment::BlockMatch {
  scopes::Scope *Over;
  scopes::Scope *Block;
  scopes::Scope *Made = nullptr;
  scopes::Scope *MadeSuper = nullptr;
  Vec<HalfRead> Read = {};
};

/// The types whose blocks are being matched, each asked for by a constraint of
/// one before it. A constraint asking about one of them reads what it has so
/// far, so what that refused is matched again, until nothing new attaches: the
/// order the blocks are written in makes no difference, and blocks that only
/// justify each other do not apply. All settle together.
SPP_EXP_CLS struct spp::analyse::utils::sup_attachment::Matching {
  Vec<scopes::Scope*> Open;
  Vec<HalfRead> Read;
  Vec<BlockMatch> Refused;

  /// Those whose header is not worked out yet, as it names a value: left until
  /// the rest are matched, as running it can need these same types.
  Vec<BlockMatch> Waiting;

  /// Whether a header's value is being run now ("AskHeaderApart"). What it needs
  /// is matched without the blocks waiting, whose own values can need what is
  /// running, until a name one declares is looked up ("AskWaitingFor").
  bool IsApart = false;
};

/// Attaching each type's super scopes - the "sup" blocks over it,
/// and the generic ones that apply to it - checking each generic
/// constraint as it goes. Over a compile's "ScopeTree", through any
/// manager walking it.
namespace spp::analyse::utils::sup_attachment {
  /// From now until the tree goes, once every block is filed and its header asked for: reading a type's super
  /// scopes attaches them first ("Scope::OnSupScopesRead"), reading an instance makes it, and a value can be
  /// worked out ("comp_generics::CanReadValues").
  SPP_EXP_FUN auto StartReading(scopes::ScopeTree &tree) -> void;

  /// For every type discovered up to this point, attach the
  /// designated supertypes to it, checking each generic
  /// constraint as it is attached. A constraint is checked
  /// against the constrained type's own supertypes, which may
  /// not be attached yet, so reading a scope's supertypes during
  /// the sweep attaches them first ("Scope::OnSupScopesRead"). A "$"
  /// mock's wait until they are read (the same hook, kept until the
  /// tree goes), as almost none are.
  SPP_EXP_FUN auto AttachAllSuperScopes(
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Before a member "name" is looked up on "scope": work out the header of any
  /// block still waiting on it, or on a super class, that would give it one. One
  /// being worked out now needs itself, which is an error (E3).
  SPP_EXP_FUN auto AskWaitingFor(
    Scope const &scope, IdentifierAst const &name, ScopeManager const &sm, CompilerMetaData &meta) -> void;

  /// Stop attaching super scopes on their first read
  /// ("Scope::OnSupScopesRead"), as the scope tree they belong to is
  /// going away.
  SPP_EXP_FUN auto StopAttachingOnRead() -> void;

  /// Attach the super scopes to one type, once ("Scope::Sups"),
  /// returning whether it attached them now. Called by the sweep,
  /// and when a generic class is instantiated.
  SPP_EXP_FUN auto AttachSpecificSuperScopes(
    Scope &scope, ScopeManager const &sm, CompilerMetaData &meta) -> bool;
}
