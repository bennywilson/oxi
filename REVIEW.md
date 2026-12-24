# Code review

Checks for `/code-review` on top of its bug hunt. Report a broken check below as a finding, not a nit.

## The code makes sense

- Each function does what its name, parameters and comment say it does.
- Units agree across a calculation: centimeters and meters, degrees and radians, seconds and milliseconds.
- `UPROPERTY` meta (`ClampMin`, `ClampMax`, `UIMin`, `UIMax`, `Units`) agrees with how the code uses the value and with its comment.

## No dead code

Check the code the change adds, and code outside the diff that the change leaves unused.

- No leftover debug code, unused locals or parameters, or branches that can't be reached.
- Every function, property, enum value and include has a reader. A member that is written but never read is dead, and so is an enum value that is produced but never compared.
- A replaced system is removed whole: its types, enum values, helpers, timers and properties.
- Before calling a `UFUNCTION`, `UPROPERTY` or `BlueprintType` item dead, search the `.uasset` files under `Content/` for its name, as ASCII and as UTF-16. Blueprints can use it without any C++ reference.

## No needless complexity

Report code that is more complex than its job needs, and name the simpler shape in the finding. Report it only when the simpler version is clearly smaller or removes a way to get it wrong, not as a style preference.

- State lives in one place. Flag a value kept in two places that can drift apart, or a stored value that can be derived from others.
- One job is done in one place. Flag logic that duplicates another function or that one shared helper could cover.
- Flag wrappers and parameters that only pass values through, and special cases the general path already handles.
- Flag generality nothing uses: virtual functions nobody overrides, options nobody sets, enums with one value in use.
- Flag deep nesting that an early return would flatten.

## Line length

- No line the change adds or edits is longer than 150 columns, counting a tab as 4. This is `max_line_length` in the engine's `.editorconfig`.
- Wrap long doc comments, argument lists, and `UPROPERTY` or `UFUNCTION` specifiers across lines. A string literal, URL or include path that can't be split is exempt.

## Epic C++ coding standard

Apply Epic's C++ Coding Standard for Unreal Engine to lines the change adds or edits. Don't flag untouched lines, since the standard itself says to fix minor violations only on lines you are already editing. The standard's comment guidance is replaced by the comment rules in this file.

Naming

- PascalCase for types, functions, variables and parameters, with no underscores. This includes parameters: `StopReason`, not `stopReason`.
- Type prefixes: `U` for UObject classes, `A` for actors, `S` for Slate widgets, `I` for interfaces, `T` for templates, `E` for enums, `F` for other classes and structs. Booleans start with `b`.
- A function that returns bool asks a question (`IsRunning`, `ShouldDash`). Other functions are verbs naming their effect, or their return value when they have no effect. No names starting with "Handle" or "Process".
- Reference parameters the function writes to start with `Out`.
- Macros are all caps with underscores.
- Names are clear and not over-abbreviated, and the wider the scope, the more descriptive the name.
- U.S. English spelling in names and comments.
- Inclusive language: no master/slave or blacklist/whitelist. Use primary/replica and allow list/deny list.

Types and language

- `nullptr`, never `NULL`.
- Sized integer types (`int32`, `uint8` and so on) for anything serialized or replicated, including `UPROPERTY` fields. Plain `int` only where the width doesn't matter.
- `auto` only for a lambda, a long iterator type, or template code where the type is hard to name. No structured bindings.
- Range-based `for` where it fits. `TMap` loops use the pair's `Key` and `Value` fields.
- Lambdas are a few statements long and list their captures explicitly, never `[&]` or `[=]`. A lambda that runs later never captures by reference, and reaches UObjects through `TWeakObjectPtr` or `CreateWeakLambda`.
- `enum class`, not namespaced enums or `TEnumAsByte`. Blueprint-exposed enums are `uint8`. Flag enums use `ENUM_CLASS_FLAGS`, have `None = 0`, and are tested with `!= EFlags::None`.
- An override says both `virtual` and `override`.
- String literals are wrapped in `TEXT()`.
- `MoveTemp` to move containers and strings.

Const

- Parameters the function doesn't modify are passed by const reference or const pointer. Methods that don't modify the object are `const`. Loops that don't modify the container iterate by const.
- Prefer `const` on by-value parameters and locals, the same in the declaration and the definition.
- `T* const` for a const pointer. No `const` on a by-value return type.

Formatting

- Opening braces go on their own line. Every `if`, `else` and loop body has braces, even for one statement.
- Tabs for indentation, spaces only for alignment after other text.
- In a `switch`, every case ends in `break`, `return`, `continue` or a `// falls through` comment, and there is a `default` case.
- No space between a function name and its `(`. The `*` or `&` sits on the type: `FVector* Ptr`.
- Every file ends with a newline.

Structure

- Headers use `#pragma once` and forward-declare instead of including where they can. Each file directly includes every header it uses.
- No `using` declarations at global scope, even in a .cpp, because of unity builds. No namespace around a `UCLASS` or `USTRUCT`.
- A class declares its public interface first. Members are private unless they are part of the interface, and data only derived classes need is private with protected accessors.
- A variable is declared right before its first use. Long functions are split into named helpers, and complicated expressions get named locals.
- No variable shadows another.
- Call arguments use named constants, not bare literals.
- No non-trivial static variables defined in headers.
- Compiler warnings are fixed, not suppressed.

API design

- No bool parameter used as a flag. Use an enum, unless the bool is the whole state, as in `SetEnabled(bool bEnabled)`.
- A long parameter list becomes a struct.
- UObjects are passed by pointer, and the code handles or documents null.
- Interfaces start with `I`, are abstract, and have no member variables.

## Comments are accurate

- A comment's claims hold for the code it sits on: behavior, units, ranges, defaults, and what 0 or null means.
- A change to behavior updates every comment that describes it, including the doc comment on the declaration in the header.
- A comment that names a function, property or class names one that exists.

## Comment style

Apply to comments the change adds or edits. These rules mirror `.claude/rules/code-comments.md`. Change both together.

Comments read like API docs. Keep them short.

- Document the contract: what a class, function or property does, its units and ranges, and what 0 or null means.
- Use a line comment for why only when the code can't show it, such as an engine quirk or an ordering requirement.
- Keep comments timeless. State what is always true of the code, not a story of what happens step by step.
- Don't narrate changes or history ("now", "used to", "previously", "for now").
- Don't explain design rationale, plans, or features that don't exist yet.
- Don't mention other systems that happen to use the code.
- Don't restate what the code does.
- Match the file's existing style, for example `/** Fire Input Action */` on input properties.
- No semicolons, em dashes, or filler ("simply", "just", "note that", "ensures", "robust", "seamlessly").
