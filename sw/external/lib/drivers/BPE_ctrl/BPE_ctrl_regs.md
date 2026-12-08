## Summary

| Name                               | Offset   |   Length | Description             |
|:-----------------------------------|:---------|---------:|:------------------------|
| BPE_ctrl.[`ibias_sel`](#ibias_sel) | 0x0      |        4 | Select the bias current |
| BPE_ctrl.[`ch_en`](#ch_en)         | 0x4      |        4 | Enable a channel        |

## ibias_sel
Select the bias current
- Offset: `0x0`
- Reset default: `0x7`
- Reset mask: `0x3f`

### Fields

```wavejson
{"reg": [{"name": "ibias_sel", "bits": 6, "attr": ["rw"], "rotate": 0}, {"bits": 26}], "config": {"lanes": 1, "fontsize": 10, "vspace": 80}}
```

|  Bits  |  Type  |  Reset  | Name      | Description   |
|:------:|:------:|:-------:|:----------|:--------------|
|  31:6  |        |         |           | Reserved      |
|  5:0   |   rw   |   0x7   | ibias_sel |               |

## ch_en
Enable a channel
- Offset: `0x4`
- Reset default: `0x10`
- Reset mask: `0x3f`

### Fields

```wavejson
{"reg": [{"name": "ch_en", "bits": 6, "attr": ["rw"], "rotate": 0}, {"bits": 26}], "config": {"lanes": 1, "fontsize": 10, "vspace": 80}}
```

|  Bits  |  Type  |  Reset  | Name   | Description   |
|:------:|:------:|:-------:|:-------|:--------------|
|  31:6  |        |         |        | Reserved      |
|  5:0   |   rw   |  0x10   | ch_en  |               |

