import bb.cascades 1.3

// Active frame (minimised-app tile). MultiCover lets the BlackBerry Passport pick the tile size:
// the OS uses the High level for the large frame (440x486) and the Medium level for the small
// frame (440x196) once many apps are minimised. Other devices use one tile.
// The image paths are set by the C++ side through largeImage / smallImage.
MultiCover {
    id: multiCover

    // Image sources, set from C++ right after the QML is created (QmlDocument context
    // properties only accept QObject*, not QString).
    property string largeImage: ""
    property string smallImage: ""

    SceneCover {
        MultiCover.level: CoverDetailLevel.High

        content: Container {
            layout: DockLayout {
            }
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            background: Color.Black

            ImageView {
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                scalingMethod: ScalingMethod.AspectFill
                imageSource: multiCover.largeImage
            }
        }
    }

    SceneCover {
        MultiCover.level: CoverDetailLevel.Medium

        content: Container {
            layout: DockLayout {
            }
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            background: Color.Black

            ImageView {
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                scalingMethod: ScalingMethod.AspectFill
                imageSource: multiCover.smallImage
            }
        }
    }
}
