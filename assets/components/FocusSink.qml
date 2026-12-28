import bb.cascades 1.4

// Invisible 1px focus target (same idea as Zalo10). Cascades puts the trackpad highlight on the
// first focusable control, here a header button. This takes the focus instead and draws nothing.
Container {
    preferredWidth: 1
    preferredHeight: 1
    locallyFocused: true
    navigation.focusPolicy: NavigationFocusPolicy.Focusable
    navigation.defaultHighlightEnabled: false
}
