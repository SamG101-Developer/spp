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
use(spp::asts, struct Ast);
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

  /// Whether a header's value is being run now ("QueryHeaderApart"). What it
  /// needs is matched without the blocks waiting, whose own values can need what
  /// is running, until a name one declares is looked up ("QueryHeadersFor").
  bool IsApart = false;
};

/// Attaching each type's super scopes - the "sup" blocks over it,
/// and the generic ones that apply to it - checking each generic
/// constraint as it goes. Over a compile's "ScopeTree", through any
/// manager walking it.
namespace spp::analyse::utils::sup_attachment {
  /// From now until the tree goes, once every block is filed and its header asked for: reading a type's super
  /// scopes attaches them first ("AttachOnRead"), reading an instance makes it, and a value can be
  /// worked out ("comp_generics::CanReadValues").
  SPP_EXP_FUN auto StartReading(scopes::ScopeTree &tree) -> void;

  /// Work out the header of a block no type was matched against, for its errors
  /// and what it names: one put off, as it names a value.
  SPP_EXP_FUN auto SettleHeader(
    Scope const &block, ScopeManager const &sm) -> void;

  /// Before a member or nested type "name" is looked up on "scope": work out the header of any
  /// block still waiting on it, or on a super class, that would give it one. One
  /// being worked out now needs itself, which is an error (E3).
  SPP_EXP_FUN auto QueryHeadersFor(
    Scope const &scope, asts::Ast const &name, ScopeManager const &sm, CompilerMetaData &meta) -> void;

  /// Before "read"'s super scopes are read, once they can be ("on_demand::CanReadSups"): attach them if they are not
  /// yet, or note that they were read half matched ("Matching::Read"). The one door such reads go through is
  /// "Scope::GetDirectSupScopes". It can be reached from the middle of any analysis (keying a type, a lookup inside a
  /// qualified name), and is not part of it, so it has a manager and a clean context of its own.
  SPP_EXP_FUN auto AttachOnRead(Scope const &read) -> void;

  /// Attach the super scopes to one type, once ("Scope::Sups"),
  /// returning whether it attached them now. Called when they are
  /// first read, and when a generic class is instantiated.
  SPP_EXP_FUN auto AttachSpecificSuperScopes(
    Scope &scope, ScopeManager const &sm, CompilerMetaData &meta) -> bool;
}
