# coconext design documents

These documents record the design of coconext: the decisions, the reasons for them, and the alternatives that were rejected. They are for agents and for developers who want the design without reading the C++. User documentation is in `docs/source/`.

## Index

- [principles.md](principles.md): library priorities and API style rules that apply everywhere.
- [types/overview.md](types/overview.md): static and dynamic types, names, ranges, storage, and header layout.
- [types/conversion.md](types/conversion.md): construction by value, `as()` reinterpretation, and no implicit conversions.
- [types/numeric-semantics.md](types/numeric-semantics.md): result widths, mixing, `resize()`, TO ranges, and null ranges.
- [types/equality.md](types/equality.md): which types compare equal and why.
- [types/logic-and-bit.md](types/logic-and-bit.md): the `Logic` and `Bit` scalars and resolution.
- [python-bindings.md](python-bindings.md): the rules for the `_pycoconext` Python API.
- [test-plan.md](test-plan.md): the support tiers, the release builds, the test suites, and the CI workflows.

Not yet written: the scheduler and the integer storage kernels.

## Conventions

- Write the current design as normative statements. The history of a decision belongs in the commit messages.
- Each document has these parts where they apply: the decision, the reason, the rejected alternatives, and the open questions. Keep the rejected alternatives, so that nobody proposes them again without new information.
- Use exact identifiers and file paths, so that a search finds them. Do not use line numbers.
- Keep each document short and about one topic.
- If a change alters a decision, update the document in the same commit.
