# Module `png`

Module `png` · source file `encode.qxs`

The module writes non-interlaced [PNG images](https://www.w3.org/TR/png-3/)
with eight bits per channel. The encoder borrows a rectangular pixel buffer
for the duration of the operation.

## `png::image_view`

```quxlang
::pixel_format ENUM [rgb8, rgba8 DEFAULT];
::invalid_image STRUCT {}

::image_view STRUCT NO_IMPLICIT_DEFAULT_CONSTRUCTOR
.CONSTRUCTOR FUNCTION(@width SZ, @height SZ, @pixels io::buffer_const_ref,
  @format pixel_format DEFAULT(pixel_format::rgba8), @stride SZ DEFAULT(0))
.encode FUNCTION(@output MUT& io::byte_writer) CONST
.save FUNCTION(@path CONST& std::string) CONST
```

Rows start at the top of the image. The first three bytes of a pixel
represent red, green and blue, in that order. An RGBA pixel has a fourth
byte containing unassociated alpha. The stride counts bytes between the
starts of adjacent rows. A zero stride selects tightly packed storage.
Padding after the last row is optional.

The constructor throws `png::invalid_image` if either dimension is outside
1 through 2³¹ − 1, if the stride is shorter than a row or if the input
omits any pixel. The caller keeps the input alive while the view is used.

`encode` appends an entire image to independent output storage. The
encoder applies the Sub filter to each row, uses
[`compress::write_zlib`](../compress/index.md#compresswrite_zlib) for the
image data and computes each chunk checksum with
[`compress::crc32`](../compress/index.md#compresscrc32). Encoding takes
linear time and temporary storage proportional to the pixel count.

`save` encodes the image, replaces the named file and closes it. File
access uses [`io::open_replace`](../io/filesystem.md). The operation
propagates allocation and I/O failures. A failed close raises
`io::incomplete_write`.

## Example

The following function appends one red pixel with partial opacity.

```quxlang
IMPORT io;
IMPORT png;

::red_pixel FUNCTION(@output MUT& io::byte_writer)
{
  VAR pixel [4]BYTE :[255, 0, 0, 128];
  VAR image png::image_view :(@width 1, @height 1,
    @pixels io::buffer_const_ref(@data pixel[&0], @size pixel.SIZE()));
  image.encode(@output output);
}
```
