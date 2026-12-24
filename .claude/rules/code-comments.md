# Code comments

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
