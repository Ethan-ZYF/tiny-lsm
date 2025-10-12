# TinyLSM Documentation

This directory contains comprehensive documentation for the TinyLSM storage engine, designed to be parsed by Doxygen.

## Documentation Structure

### Core Documentation Files
- `main_page.dox` - Main documentation index and overview
- `lsm_engine.dox` - Comprehensive LSM engine documentation
- `lsm_iterators.dox` - Iterator system documentation
- `lsm_compaction.dox` - Compaction system documentation
- `lsm_transactions.dox` - Transaction system documentation

### Enhanced Header Files
The header files in `../include/` have been enhanced with detailed Doxygen comments:
- `engine.h` - Main engine classes (LSMEngine, LSM)
- `iterator/iterator.h` - Core iterator interfaces (BaseIterator, HeapIterator)
- `lsm/two_merge_iterator.h` - Two-way merge iterator
- `lsm/level_iterator.h` - Level iterator implementation

## Generating Documentation

### Prerequisites
- Doxygen (version 1.8.0 or later)
- Graphviz (for diagrams)
- LaTeX (optional, for formulas)

### Generate Documentation
```bash
# From the docs directory
doxygen Doxyfile

# Or from the project root
cd docs && doxygen Doxyfile
```

### View Documentation
After generation, open `html/index.html` in your web browser.

## Documentation Features

### Comprehensive Coverage
- **API Reference**: Complete documentation of all classes, methods, and functions
- **Architecture Overview**: Detailed architectural documentation with diagrams
- **Usage Examples**: Code examples for common use cases
- **Performance Guidelines**: Performance characteristics and optimization tips
- **Configuration Guide**: Complete configuration reference

### Interactive Elements
- **Cross-references**: Links between related components
- **Inheritance diagrams**: Visual class hierarchy
- **Collaboration diagrams**: Show relationships between classes
- **Call graphs**: Function call relationships
- **Source browsing**: Clickable source code with syntax highlighting

### Search and Navigation
- **Full-text search**: Search across all documentation
- **Module grouping**: Organized by functional areas
- **Alphabetical index**: Quick access to all documented elements
- **File list**: Browse documentation by source file

## Documentation Standards

### Comment Style
We use Qt-style Doxygen comments:
```cpp
/**
 * @brief Brief description
 * @details Detailed description
 * @param param_name Parameter description
 * @return Return value description
 * @see Related functions/classes
 * @ingroup Module group
 * @code
 * // Usage example
 * @endcode
 */
```

### Documentation Sections
- **@brief**: One-line summary
- **@details**: Extended description
- **@param**: Parameter documentation
- **@return**: Return value documentation
- **@see**: Cross-references
- **@ingroup**: Group membership
- **@code/@endcode**: Code examples
- **@section**: Major documentation sections

### Groups and Modules
- **lsm_engine**: Core engine components
- **lsm_iterators**: Iterator system
- **lsm_compaction**: Compaction algorithms
- **lsm_transactions**: Transaction management

## Updating Documentation

### Adding New Components
1. Add Doxygen comments to header files
2. Update relevant `.dox` files
3. Regenerate documentation
4. Verify links and cross-references

### Code Changes
When modifying code:
1. Update parameter documentation if signatures change
2. Update usage examples if behavior changes
3. Add @deprecated tags for deprecated functions
4. Update @see references if related functions change

## Best Practices

### Writing Good Documentation
- **Be concise**: Clear and brief descriptions
- **Use examples**: Include practical code examples
- **Cross-reference**: Link to related functions and classes
- **Document edge cases**: Note special behavior and limitations
- **Keep updated**: Maintain documentation with code changes

### Diagram Guidelines
- Use meaningful names for diagram nodes
- Keep diagrams focused and uncluttered
- Use consistent styling across diagrams
- Include diagrams in relevant documentation sections

## Troubleshooting

### Common Issues
1. **Missing diagrams**: Ensure Graphviz is installed and accessible
2. **Incomplete documentation**: Check that all header files are included in INPUT
3. **Broken links**: Verify file paths and cross-references
4. **Missing groups**: Check @ingroup tags match defined groups

### Getting Help
- Check Doxygen documentation: https://www.doxygen.nl/manual/
- Review generated warnings and errors
- Ensure all prerequisites are installed
- Verify file permissions and paths

## Contributing

To improve documentation:
1. Follow established comment style and structure
2. Test documentation generation locally
3. Include examples for new functionality
4. Update relevant overview pages
5. Verify all cross-references work correctly