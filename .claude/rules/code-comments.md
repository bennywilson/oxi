# Code comments

Comments read like API docs. Keep them short.

- Document the contract: what a class, function or property does, its units and ranges, and what 0 or null means.
- State invariants and clamping explicitly.
- Use active phrasing in short single-clause sentences.
- No mid-sentence asides or backtracking commas. A short parenthetical may give units or a clamp, such as (cm) or (clamped to MaxLength).
- Use a line comment for why only when the code can't show it, such as an engine quirk or an ordering requirement.
- Keep comments timeless. Don't narrate changes or history ("now", "used to", "previously", "for now").
- Don't narrate or restate the code. Don't explain design rationale, plans, or features that don't exist yet.
- Don't narrate engine code. State the requirement or hazard in one line and name the setting or function so the reader can look it up. Explain engine behavior only when a name alone can't lead the reader to it.
- Don't mention other systems that happen to use the code.
- Don't use gendered pronouns (he, she, his, her) for characters. Name the subject, such as "the soldier", or rephrase.
- Use "it", "its" or "they" only when exactly one noun in the comment could be the referent. When the comment names two or more things, repeat the noun.
- Match the file's existing style, for example `/** Fire Input Action */` on input properties.
- No semicolons, em dashes, or filler ("simply", "just", "note that", "ensures", "robust", "seamlessly").

Gold example:
`// Returns the 2D screen-space vector (clamped to MaxLength) from OutputPixel to where that surface at view depth Depth reprojects when viewed from CameraStart.`

Guard clause:
- Bad: `// If the pixel is too close to the camera, return early, since it's probably the gun.`
- Good: `// Pixels nearer than NearDepth keep their color.`

Engine dependency:
- Bad: `// The controller aims its control rotation at the focus. The pawn turns to match through bUseControllerDesiredRotation (turns at RotationRate), which bOrientRotationToMovement overrides.`
- Good: `// Turning the pawn requires bUseControllerDesiredRotation or bUseControllerRotationYaw.`

Ambiguous pronoun:
- Bad: `/** Threat's speed toward the enemy (cm/s). Negative when it moves away. */`
- Good: `/** Threat's speed toward the enemy (cm/s). Negative when the threat moves away. */`
