# Contributing

## Version bumps before commits

Use the version format `2.x.yy`. Before creating each commit, check whether the user has specified the version bump for that commit.

- **Major bump (`major-x`)**: increment `x` by one and reset `yy` to `00`. For example, `2.3.07` becomes `2.4.00`.
- **Minor bump (`minor-y`)**: keep `x` unchanged and increment `yy` by one. For example, `2.3.07` becomes `2.3.08`.

The previous two-part project version `2.33` corresponds to `2.3.03` in this format. For example, a minor bump from `2.4.00` becomes `2.4.01`.

If the user has not specified the bump, ask them to choose `major-x` or `minor-y` before committing. Do not create the commit until they answer. A request to push does not supply a bump choice: ask before making any commit needed for that push, and do not push until the required choice is clear. For multiple commits, confirm the bump for each commit unless the user explicitly says one choice applies to all of them.

When applying a bump, update the project version references consistently. The release instructions in [README.md](README.md#release-builds) identify the project file and README version that must agree.

## Editor layout SVG

[EditorLayout.svg](Source/Design/EditorLayout.svg) is the editable layout reference for the plugin editor. Draft layout changes in the SVG first. When implementing an approved layout, compare the SVG with a fresh UI capture and include both the SVG and the editor changes in the same commit.
