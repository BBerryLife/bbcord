import bb.cascades 1.4

Container {
    id: row
    property alias title: label.text
    property alias icon: image.imageSource
    signal picked

    horizontalAlignment: HorizontalAlignment.Fill
    layout: StackLayout {
        orientation: LayoutOrientation.LeftToRight
    }
    topPadding: ui.du(1.2)
    bottomPadding: ui.du(1.2)
    leftPadding: ui.du(1.5)
    rightPadding: ui.du(1.5)
    gestureHandlers: TapHandler {
        onTapped: {
            row.picked();
        }
    }

    ImageView {
        id: image
        preferredWidth: ui.du(5.5)
        preferredHeight: ui.du(5.5)
        minWidth: ui.du(5.5)
        verticalAlignment: VerticalAlignment.Center
        scalingMethod: ScalingMethod.AspectFit
    }
    Label {
        id: label
        leftMargin: ui.du(1.8)
        verticalAlignment: VerticalAlignment.Center
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1.0
        }
        textStyle.color: Color.White
    }
}
