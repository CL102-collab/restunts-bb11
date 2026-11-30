package org.restunts.genghost;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;
import org.restunts.android.GameDataImport;

public final class CarResourcesTest {
    private static final byte[] CONTENT = {1, 2, 3};
    private static final int SUPPORTED_RESOURCE_COUNT = 9;

    private static void require(boolean value, String message) {
        if (!value) {
            throw new AssertionError(message);
        }
    }

    public static void main(String[] args) throws Exception {
        File root = Files.createTempDirectory("restunts-car-resources-test").toFile();
        try {
            File assets = new File(root, "assets");
            List<String> copied = new ArrayList<>();
            ByteArrayOutputStream bytes = new ByteArrayOutputStream();
            try (ZipOutputStream archive = new ZipOutputStream(bytes)) {
                archive.putNextEntry(new ZipEntry("CaRbNdL.ReS"));
                archive.write(CONTENT);
                archive.closeEntry();
            }
            byte[] bundledArchive = bytes.toByteArray();
            CarResources.prepare(assets, new String[] {"CaRTerR.ReS", "STMCMU.3SH", "StMcMu.H3d", "STDAMCMU.VSH",
                "CARMCMU.RES", "CARPACK.PRE", "STPACK.P3S", "STDBPACK.PVS", "BnDl.ZiP", "README.TXT",
                "../OUTSIDE.RES", "nested/CARNEST.RES"}, name -> {
                    copied.add(name);
                    return new ByteArrayInputStream(name.equals("BnDl.ZiP") ? bundledArchive : CONTENT);
                });
            require(copied.size() == SUPPORTED_RESOURCE_COUNT, "Only supported immediate car resources may be extracted");
            require(Arrays.equals(Files.readAllBytes(new File(assets, "cars/carterr.res").toPath()), CONTENT),
                "Bundled resources must retain their bytes under normalized names");
            require(Arrays.equals(Files.readAllBytes(new File(assets, "cars/stmcmu.h3d").toPath()), CONTENT),
                "Optional HyperVision meshes must be extracted with their classic car resources");
            require(Arrays.equals(Files.readAllBytes(new File(assets, "cars/bndl.zip").toPath()), bundledArchive),
                "Bundled car archives must remain a single file with their original bytes");
            require(!new File(root, "OUTSIDE.RES").exists(), "Car extraction must stay in its folder");
        } finally {
            GameDataImport.delete(root);
        }
        System.out.println("PASS: bundled loose and archived car resources");
    }
}
