# Building Doxygen Documentation

To build the **CAPIO-CL** documentation, you need **Doxygen** installed. **LaTeX** is optional but required if you wish to generate the PDF version.

## Examples in the manual
Write the code blocks as ```` ```yaml ````, without a space before the language. A `yaml` block
immediately followed by a `json` block, or the reverse, is shown as one example with two tabs.

## Steps
- Navigate to the `doxygen` directory.
- To build the HTML documentation, run:
   ```bash
   make
   ```
-  To build the PDF documentation, run:
   ```bash
   make pdf
   ```
   This will produce a pdf file named `documentation.pdf` which will contain the documentation in a PDF version.