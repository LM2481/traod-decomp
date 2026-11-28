// Import symbols from config/pal/symbol_addrs.txt into the active Ghidra program.
// @category TRAOD

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.SourceType;
import java.io.File;
import java.nio.file.Files;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

public class ImportSymbols extends GhidraScript {
    private static final Pattern SYM_RE = Pattern.compile("^([A-Za-z_][A-Za-z0-9_]*)\\s*=\\s*0x([0-9A-Fa-f]+)\\s*;");

    @Override
    protected void run() throws Exception {
        File symFile = new File(getSourceFile().getFile(false).getParentFile().getParentFile(), "config/pal/symbol_addrs.txt");
        if (!symFile.exists()) {
            printerr("symbol_addrs.txt not found: " + symFile.getAbsolutePath());
            return;
        }
        int count = 0;
        for (String line : Files.readAllLines(symFile.toPath())) {
            Matcher m = SYM_RE.matcher(line.trim());
            if (!m.find()) continue;
            String name = m.group(1);
            long addrVal = Long.parseLong(m.group(2), 16);
            Address addr = toAddr(addrVal);
            Function func = getFunctionAt(addr);
            if (func != null) {
                func.setName(name, SourceType.USER_DEFINED);
            } else {
                createLabel(addr, name, true, SourceType.USER_DEFINED);
            }
            count++;
        }
        println("Imported " + count + " symbols from " + symFile.getAbsolutePath());
    }
}
